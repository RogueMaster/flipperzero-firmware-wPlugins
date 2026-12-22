#include "uhf_scan_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PATH_BYTES     128u
#define MANIFEST_BYTES 512u
#define MANIFEST_MAGIC "SMF1"
#define EXTRA_FREE     (1024u * 1024u)

struct SeaderUhfScanFile {
    Storage* storage;
    File* active;
    char data_path[2][PATH_BYTES];
    char manifest_path[PATH_BYTES];
    char index_path[PATH_BYTES];
    char tid_path[PATH_BYTES];
    uint32_t generation;
    uint32_t end;
    uint32_t log_bytes;
    uint32_t run_count;
    uint32_t unique;
    uint64_t committed_reads;
    uint8_t active_id;
    bool complete;
    bool incomplete;
    bool processing;
    bool saved;
    bool requires_recovery;
    uint32_t base_bytes;
    uint32_t base_count;
};

typedef struct {
    File* file;
    uint32_t position;
    // Set on a merge source: reads report progress and may cancel the merge.
    SeaderUhfScanProgress progress;
    void* progress_context;
    uint32_t total;
    uint32_t done;
    uint16_t scale;
    bool cancelled;
} FileIo;

typedef struct {
    uint32_t generation;
    uint32_t end;
    uint32_t log_bytes;
    uint32_t run_count;
    uint32_t unique;
    uint64_t committed_reads;
    uint8_t active_id;
    bool complete;
    bool incomplete;
    bool processing;
} ManifestState;

static uint32_t get32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void put32(uint8_t* p, uint32_t v) {
    for(unsigned i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> (8u * i));
}

static uint32_t crc32(const uint8_t* data, size_t len) {
    return ~seader_uhf_scan_crc32_update(0xffffffffu, data, len);
}

static bool file_crc32(File* file, uint32_t* result) {
    uint64_t size = storage_file_size(file);
    if(size > UINT32_MAX || !storage_file_seek(file, 0, true)) return false;
    uint8_t bytes[128];
    uint32_t crc = 0xffffffffu;
    for(uint32_t offset = 0; offset < size;) {
        size_t n = size - offset;
        if(n > sizeof(bytes)) n = sizeof(bytes);
        if(storage_file_read(file, bytes, n) != n) return false;
        crc = seader_uhf_scan_crc32_update(crc, bytes, n);
        offset += n;
    }
    *result = ~crc;
    return true;
}

#define crc16 seader_uhf_scan_crc16

static bool path_make(char* out, size_t cap, const char* base, const char* suffix) {
    int n = snprintf(out, cap, "%s%s", base, suffix);
    return n > 0 && (size_t)n < cap;
}

static bool file_read_at(void* context, uint32_t offset, uint8_t* out, size_t len) {
    FileIo* io = context;
    if(io->position != offset && !storage_file_seek(io->file, offset, true)) return false;
    io->position = offset;
    if(storage_file_read(io->file, out, len) != len) return false;
    io->position += len;
    if(io->progress) {
        io->done += len;
        uint32_t done = io->done < io->total ? io->done : io->total;
        /* Kilobytes keep this in 32 bits; the log is at most 8 MiB. */
        uint16_t permille = (uint16_t)((done >> 10) * io->scale / ((io->total >> 10) + 1u));
        if(!io->progress(io->progress_context, permille)) {
            io->cancelled = true;
            return false;
        }
    }
    return true;
}

static bool file_append(void* context, const uint8_t* data, size_t len) {
    FileIo* io = context;
    if(storage_file_write(io->file, data, len) != len) return false;
    io->position += len;
    return true;
}

static bool file_write_at(void* context, uint32_t offset, const uint8_t* data, size_t len) {
    FileIo* io = context;
    if(io->position != offset && !storage_file_seek(io->file, offset, true)) return false;
    io->position = offset;
    return file_append(context, data, len);
}

static bool file_sync(void* context) {
    return storage_file_sync(((FileIo*)context)->file);
}

static SeaderUhfScanIo make_io(FileIo* file) {
    return (SeaderUhfScanIo){
        .context = file,
        .read_at = file_read_at,
        .append = file_append,
        .write_at = file_write_at,
        .sync = file_sync};
}

static bool open_file(File* file, const char* path, FS_AccessMode access, FS_OpenMode mode) {
    if(storage_file_open(file, path, access, mode)) return true;
    storage_file_close(file);
    return false;
}

static void manifest_encode(const SeaderUhfScanFile* session, uint32_t generation, uint8_t* slot) {
    memset(slot, 0, MANIFEST_BYTES);
    memcpy(slot, MANIFEST_MAGIC, 4);
    put32(slot + 4, generation);
    slot[8] = session->active_id;
    slot[9] = session->complete;
    slot[10] = session->incomplete;
    slot[11] = session->processing;
    put32(slot + 12, session->end);
    put32(slot + 16, session->log_bytes);
    put32(slot + 20, session->run_count);
    put32(slot + 24, session->unique);
    put32(slot + 28, (uint32_t)session->committed_reads);
    put32(slot + 32, (uint32_t)(session->committed_reads >> 32));
    put32(slot + 36, crc32(slot, 36));
}

static bool manifest_decode(const uint8_t* slot, ManifestState* state) {
    if(memcmp(slot, MANIFEST_MAGIC, 4) || crc32(slot, 36) != get32(slot + 36) || slot[8] > 1)
        return false;
    state->generation = get32(slot + 4);
    state->active_id = slot[8];
    state->complete = slot[9] != 0;
    state->incomplete = slot[10] != 0;
    state->processing = slot[11] != 0;
    state->end = get32(slot + 12);
    state->log_bytes = get32(slot + 16);
    state->run_count = get32(slot + 20);
    state->unique = get32(slot + 24);
    state->committed_reads = (uint64_t)get32(slot + 28) | ((uint64_t)get32(slot + 32) << 32);
    return state->end <= SEADER_UHF_SCAN_LOG_LIMIT;
}

static void manifest_apply(SeaderUhfScanFile* session, const ManifestState* state) {
    session->generation = state->generation;
    session->active_id = state->active_id;
    session->complete = state->complete;
    session->incomplete = state->incomplete;
    session->processing = state->processing;
    session->end = state->end;
    session->log_bytes = state->log_bytes;
    session->run_count = state->run_count;
    session->unique = state->unique;
    session->committed_reads = state->committed_reads;
}

static bool manifest_matches(const SeaderUhfScanFile* session, const ManifestState* state) {
    return session->generation == state->generation && session->active_id == state->active_id &&
           session->complete == state->complete && session->incomplete == state->incomplete &&
           session->processing == state->processing && session->end == state->end &&
           session->log_bytes == state->log_bytes && session->run_count == state->run_count &&
           session->unique == state->unique && session->committed_reads == state->committed_reads;
}

static SeaderUhfScanStatus index_walk(
    SeaderUhfScanFile* session,
    bool verify,
    SeaderUhfScanProgress progress,
    void* progress_context);
#define index_build(session) (index_walk(session, false, NULL, NULL) == SeaderUhfScanOk)
#define index_valid(session) (index_walk(session, true, NULL, NULL) == SeaderUhfScanOk)

static bool manifest_write(SeaderUhfScanFile* session) {
    File* file = storage_file_alloc(session->storage);
    bool ok = open_file(file, session->manifest_path, FSAM_READ_WRITE, FSOM_OPEN_EXISTING);
    if(ok) {
        uint8_t slot[MANIFEST_BYTES];
        uint32_t next_generation = session->generation + 1u;
        manifest_encode(session, next_generation, slot);
        ok = storage_file_seek(file, (next_generation & 1u) * MANIFEST_BYTES, true) &&
             storage_file_write(file, slot, sizeof(slot)) == sizeof(slot) &&
             storage_file_sync(file);
        if(ok) session->generation = next_generation;
        storage_file_close(file);
    }
    storage_file_free(file);
    if(!ok) session->requires_recovery = true;
    return ok;
}

static SeaderUhfScanFile* alloc_session(Storage* storage, const char* base_path) {
    if(!storage || !base_path) return NULL;
    SeaderUhfScanFile* s = malloc(sizeof(*s));
    if(!s) return NULL;
    memset(s, 0, sizeof(*s));
    s->storage = storage;
    if(!path_make(s->data_path[0], PATH_BYTES, base_path, ".0") ||
       !path_make(s->data_path[1], PATH_BYTES, base_path, ".1") ||
       !path_make(s->manifest_path, PATH_BYTES, base_path, ".manifest") ||
       !path_make(s->index_path, PATH_BYTES, base_path, ".idx") ||
       !path_make(s->tid_path, PATH_BYTES, base_path, ".tid")) {
        free(s);
        return NULL;
    }
    s->active = storage_file_alloc(storage);
    return s;
}

SeaderUhfScanFile* seader_uhf_scan_file_begin(Storage* storage, const char* base_path) {
    SeaderUhfScanFile* s = alloc_session(storage, base_path);
    if(!s) return NULL;
    storage_common_remove(storage, s->data_path[1]);
    storage_common_remove(storage, s->index_path);
    storage_common_remove(storage, s->tid_path);
    if(!open_file(s->active, s->data_path[0], FSAM_READ_WRITE, FSOM_CREATE_ALWAYS)) {
        seader_uhf_scan_file_close(s);
        return NULL;
    }
    File* manifest = storage_file_alloc(storage);
    bool ok = open_file(manifest, s->manifest_path, FSAM_READ_WRITE, FSOM_CREATE_ALWAYS);
    if(ok) {
        uint8_t empty[MANIFEST_BYTES] = {0};
        ok = storage_file_write(manifest, empty, sizeof(empty)) == sizeof(empty) &&
             storage_file_write(manifest, empty, sizeof(empty)) == sizeof(empty) &&
             storage_file_sync(manifest);
        storage_file_close(manifest);
    }
    storage_file_free(manifest);
    if(ok) ok = manifest_write(s);
    if(!ok) {
        seader_uhf_scan_file_close(s);
        return NULL;
    }
    return s;
}

static bool scan_prefix(SeaderUhfScanFile* s) {
    uint64_t size64 = storage_file_size(s->active);
    if(size64 > SEADER_UHF_SCAN_LOG_LIMIT) return false;
    uint32_t size = size64, offset = 0, count = 0;
    uint64_t reads = 0;
    FileIo context = {.file = s->active, .position = (uint32_t)storage_file_tell(s->active)};
    SeaderUhfScanIo io = make_io(&context);
    while(offset < size) {
        SeaderUhfScanRun run;
        if(seader_uhf_scan_run_scan(&io, offset, &run) != SeaderUhfScanOk ||
           run.next_offset > size)
            break;
        offset = run.next_offset;
        reads += run.reads;
        count++;
    }
    /* A manifest never commits bytes before the data sync. Try the older slot if they are missing. */
    if(offset < s->end || reads < s->committed_reads) return false;
    if(offset != size) {
        s->incomplete = true;
        s->complete = false;
        if(!storage_file_seek(s->active, offset, true) || !storage_file_truncate(s->active) ||
           !storage_file_sync(s->active))
            return false;
    }
    s->end = offset;
    s->log_bytes = offset;
    s->run_count = count;
    s->committed_reads = reads;
    s->base_bytes = count == 1 ? offset : 0;
    if(s->complete && count != 1 && count != 0) s->complete = false;
    if(s->complete && count == 1) {
        SeaderUhfScanRun run;
        if(seader_uhf_scan_run_scan(&io, 0, &run) != SeaderUhfScanOk) return false;
        s->unique = run.count;
    } else if(s->complete && !count) {
        s->unique = 0;
    }
    return true;
}

SeaderUhfScanFile* seader_uhf_scan_file_recover(Storage* storage, const char* base_path) {
    SeaderUhfScanFile* s = alloc_session(storage, base_path);
    if(!s) return NULL;
    File* manifest = storage_file_alloc(storage);
    uint8_t* slot = malloc(MANIFEST_BYTES);
    ManifestState first_state, second_state;
    bool ok = slot && open_file(manifest, s->manifest_path, FSAM_READ, FSOM_OPEN_EXISTING);
    bool first = false, second = false;
    if(ok) {
        first = storage_file_read(manifest, slot, MANIFEST_BYTES) == MANIFEST_BYTES &&
                manifest_decode(slot, &first_state);
        second = storage_file_read(manifest, slot, MANIFEST_BYTES) == MANIFEST_BYTES &&
                 manifest_decode(slot, &second_state);
        ok = first || second;
        storage_file_close(manifest);
    }
    free(slot);
    storage_file_free(manifest);
    bool needs_manifest_write = false;
    if(ok) {
        const ManifestState* newest =
            second && (!first || second_state.generation >= first_state.generation) ?
                &second_state :
                &first_state;
        const ManifestState* older = newest == &second_state ? (first ? &first_state : NULL) :
                                                               (second ? &second_state : NULL);
        ok = false;
        for(unsigned attempt = 0; attempt < 2; attempt++) {
            const ManifestState* candidate = attempt ? older : newest;
            if(!candidate) break;
            manifest_apply(s, candidate);
            if(open_file(
                   s->active, s->data_path[s->active_id], FSAM_READ_WRITE, FSOM_OPEN_EXISTING)) {
                if(scan_prefix(s)) {
                    ok = true;
                    needs_manifest_write = attempt != 0 || !manifest_matches(s, candidate);
                    break;
                }
                storage_file_close(s->active);
            }
        }
    }
    if(ok && s->complete && !index_valid(s) && !index_build(s)) {
        /* The final run is verified; another finish can retry the index. */
        s->complete = false;
        s->processing = true;
        needs_manifest_write = true;
    }
    if(ok && needs_manifest_write) ok = manifest_write(s);
    if(!ok) {
        seader_uhf_scan_file_close(s);
        return NULL;
    }
    return s;
}

SeaderUhfScanFile* seader_uhf_scan_file_open_saved(Storage* storage, const char* saved_path) {
    SeaderUhfScanFile* s = alloc_session(storage, saved_path);
    if(!s) return NULL;
    char marker_path[PATH_BYTES];
    bool ok = path_make(marker_path, sizeof(marker_path), saved_path, ".meta") &&
              path_make(s->index_path, sizeof(s->index_path), saved_path, ".idx") &&
              path_make(s->tid_path, sizeof(s->tid_path), saved_path, ".tid") &&
              path_make(s->data_path[0], sizeof(s->data_path[0]), saved_path, "");
    uint8_t marker[40];
    File* file = storage_file_alloc(storage);
    if(ok) ok = open_file(file, marker_path, FSAM_READ, FSOM_OPEN_EXISTING);
    if(ok) {
        ok = storage_file_read(file, marker, sizeof(marker)) == sizeof(marker);
        storage_file_close(file);
    }
    storage_file_free(file);
    if(ok) {
        ok = memcmp(marker, "SSV2", 4) == 0 && get32(marker + 28) == crc32(marker, 28) &&
             (!marker[20] || storage_file_exists(storage, s->tid_path));
    }
    if(ok) ok = open_file(s->active, saved_path, FSAM_READ, FSOM_OPEN_EXISTING);
    if(ok) {
        s->unique = get32(marker + 4);
        s->committed_reads = (uint64_t)get32(marker + 8) | ((uint64_t)get32(marker + 12) << 32);
        s->end = get32(marker + 16);
        s->run_count = s->unique ? 1 : 0;
        ok = storage_file_size(s->active) == s->end;
        if(ok && s->run_count) {
            FileIo ctx = {.file = s->active, .position = (uint32_t)storage_file_tell(s->active)};
            SeaderUhfScanIo io = make_io(&ctx);
            SeaderUhfScanRun run;
            ok = seader_uhf_scan_run_scan(&io, 0, &run) == SeaderUhfScanOk &&
                 run.next_offset == s->end && run.count == s->unique &&
                 run.reads == s->committed_reads;
        }
    }
    if(ok) {
        File* index = storage_file_alloc(storage);
        ok = open_file(index, s->index_path, FSAM_READ, FSOM_OPEN_EXISTING);
        if(ok) {
            ok = storage_file_size(index) == ((uint64_t)s->unique + 15u) / 16u * 4u;
            uint32_t index_crc;
            if(ok) ok = file_crc32(index, &index_crc) && index_crc == get32(marker + 24);
            storage_file_close(index);
        }
        storage_file_free(index);
    }
    if(!ok) {
        seader_uhf_scan_file_close(s);
        return NULL;
    }
    s->complete = true;
    s->incomplete = marker[21] != 0;
    s->saved = true;
    return s;
}

void seader_uhf_scan_file_close(SeaderUhfScanFile* s) {
    if(!s) return;
    if(s->active) {
        if(storage_file_is_open(s->active)) storage_file_close(s->active);
        storage_file_free(s->active);
    }
    free(s);
}

bool seader_uhf_scan_file_can_resume(const SeaderUhfScanFile* s) {
    if(!s || s->complete || s->processing || s->requires_recovery ||
       s->end > SEADER_UHF_SCAN_LOG_LIMIT - SEADER_UHF_SCAN_FLUSH_RESERVE)
        return false;
    uint64_t total = 0, free_bytes = 0;
    if(storage_common_fs_info(s->storage, "/ext", &total, &free_bytes) != FSE_OK) return false;
    return free_bytes >= (uint64_t)s->end + SEADER_UHF_SCAN_FLUSH_RESERVE + EXTRA_FREE;
}

bool seader_uhf_scan_file_mark_incomplete(SeaderUhfScanFile* s) {
    if(!s) return false;
    s->incomplete = true;
    if(s->requires_recovery) return false;
    return manifest_write(s);
}

static bool has_scratch_space(const SeaderUhfScanFile* s, uint32_t pending) {
    uint64_t total = 0, free_bytes = 0;
    if(storage_common_fs_info(s->storage, "/ext", &total, &free_bytes) != FSE_OK) return false;
    return free_bytes >= (uint64_t)s->end + pending + EXTRA_FREE;
}

SeaderUhfScanStatus seader_uhf_scan_file_append_table(
    SeaderUhfScanFile* s,
    SeaderUhfScanTable* table,
    uint8_t keep_recent) {
    if(!s || !table || s->complete || s->processing || !table->used || keep_recent >= table->used)
        return SeaderUhfScanInvalid;
    if(s->requires_recovery) return SeaderUhfScanIoError;
    uint32_t pending = 16u + (uint32_t)(table->used - keep_recent) * 42u;
    if(s->end > SEADER_UHF_SCAN_LOG_LIMIT - pending) {
        s->incomplete = true;
        manifest_write(s);
        return SeaderUhfScanFull;
    }
    if(!has_scratch_space(s, pending)) {
        s->incomplete = true;
        manifest_write(s);
        return SeaderUhfScanNoSpace;
    }
    if(!storage_file_seek(s->active, s->end, true)) return SeaderUhfScanIoError;
    FileIo context = {.file = s->active, .position = s->end};
    SeaderUhfScanIo io = make_io(&context);
    SeaderUhfScanRun run;
    SeaderUhfScanStatus status =
        seader_uhf_scan_stage_flush(table, keep_recent, &io, s->end, &run);
    if(status != SeaderUhfScanOk) {
        s->incomplete = true;
        storage_file_seek(s->active, s->end, true);
        storage_file_truncate(s->active);
        storage_file_sync(s->active);
        manifest_write(s);
        return status;
    }
    s->end = run.next_offset;
    s->log_bytes = s->end;
    s->run_count++;
    s->committed_reads += run.reads;
    if(!manifest_write(s)) {
        s->incomplete = true;
        return SeaderUhfScanIoError;
    }
    seader_uhf_scan_commit_flush(table, run.count);
    return SeaderUhfScanOk;
}

typedef struct {
    File* index;
    SeaderUhfScanProgress progress;
    void* progress_context;
    uint32_t rows;
    uint8_t pending[64];
    uint8_t pending_used;
    bool verify;
    bool failed;
    bool cancelled;
} IndexWalk;

static bool index_visit(void* context, uint32_t row, uint32_t offset) {
    IndexWalk* walk = context;
    if(row % 16u) return true;
    if(walk->verify) {
        uint8_t checkpoint[4];
        walk->failed = storage_file_read(walk->index, checkpoint, 4) != 4 ||
                       get32(checkpoint) != offset;
    } else {
        put32(walk->pending + walk->pending_used, offset);
        walk->pending_used += 4;
        if(walk->pending_used == sizeof(walk->pending)) {
            walk->failed = storage_file_write(walk->index, walk->pending, walk->pending_used) !=
                           walk->pending_used;
            walk->pending_used = 0;
        }
    }
    if(!walk->failed && walk->progress && row % 256u == 0 &&
       !walk->progress(walk->progress_context, (uint16_t)(700u + row * 300u / walk->rows)))
        walk->cancelled = true;
    return !walk->failed && !walk->cancelled;
}

/* One cached pass over the single final run: verifies it and writes or checks the index. */
static SeaderUhfScanStatus index_walk(
    SeaderUhfScanFile* s,
    bool verify,
    SeaderUhfScanProgress progress,
    void* progress_context) {
    IndexWalk* walk = malloc(sizeof(IndexWalk));
    if(!walk) return SeaderUhfScanIoError;
    memset(walk, 0, sizeof(*walk));
    walk->index = storage_file_alloc(s->storage);
    walk->progress = progress;
    walk->progress_context = progress_context;
    walk->verify = verify;
    SeaderUhfScanStatus status = open_file(
                                     walk->index,
                                     s->index_path,
                                     verify ? FSAM_READ : FSAM_WRITE,
                                     verify ? FSOM_OPEN_EXISTING : FSOM_CREATE_ALWAYS) ?
                                     SeaderUhfScanOk :
                                     SeaderUhfScanIoError;
    uint32_t unique = 0;
    if(status == SeaderUhfScanOk && s->run_count) {
        FileIo ctx = {.file = s->active, .position = (uint32_t)storage_file_tell(s->active)};
        SeaderUhfScanIo io = make_io(&ctx);
        SeaderUhfScanRun run;
        status = seader_uhf_scan_run_header(&io, 0, &run);
        if(status == SeaderUhfScanOk) {
            walk->rows = run.count;
            status = seader_uhf_scan_run_visit(&io, 0, &run, index_visit, walk);
        }
        if(walk->cancelled)
            status = SeaderUhfScanCancelled;
        else if(walk->failed)
            status = verify ? SeaderUhfScanCorrupt : SeaderUhfScanIoError;
        if(status == SeaderUhfScanOk &&
           (run.next_offset != s->end || run.reads != s->committed_reads))
            status = SeaderUhfScanCorrupt;
        unique = run.count;
    }
    if(status == SeaderUhfScanOk && !verify) {
        if((walk->pending_used &&
            storage_file_write(walk->index, walk->pending, walk->pending_used) !=
                walk->pending_used) ||
           !storage_file_sync(walk->index))
            status = SeaderUhfScanIoError;
    }
    if(status == SeaderUhfScanOk && verify &&
       storage_file_size(walk->index) != ((uint64_t)unique + 15u) / 16u * 4u)
        status = SeaderUhfScanCorrupt;
    if(status == SeaderUhfScanOk) s->unique = unique;
    if(storage_file_is_open(walk->index)) storage_file_close(walk->index);
    storage_file_free(walk->index);
    free(walk);
    return status;
}

/* Merges until one run is left, at most SEADER_UHF_SCAN_MERGE_FANIN runs a group. Each pass
   writes the other data file and commits it through the manifest. */
static SeaderUhfScanStatus merge_runs(
    SeaderUhfScanFile* s,
    SeaderUhfScanMergeWorkspace* workspace,
    SeaderUhfScanProgress progress,
    void* progress_context,
    uint16_t scale) {
    while(s->run_count > 1) {
        if(!has_scratch_space(s, 0)) return SeaderUhfScanNoSpace;
        uint8_t destination = s->active_id ^ 1u;
        File* target = storage_file_alloc(s->storage);
        if(!open_file(target, s->data_path[destination], FSAM_READ_WRITE, FSOM_CREATE_ALWAYS)) {
            storage_file_free(target);
            return SeaderUhfScanIoError;
        }
        FileIo source_ctx = {
            .file = s->active,
            .position = (uint32_t)storage_file_tell(s->active),
            .progress = progress,
            .progress_context = progress_context,
            .total = s->end,
            .scale = scale};
        FileIo target_ctx = {.file = target, .position = 0};
        SeaderUhfScanIo source_io = make_io(&source_ctx), target_io = make_io(&target_ctx);
        uint32_t source_offset = 0, output_offset = 0, output_runs = 0, output_count = 0;
        uint64_t output_reads = 0;
        SeaderUhfScanStatus status = SeaderUhfScanOk;
        while(source_offset < s->end) {
            SeaderUhfScanRun runs[SEADER_UHF_SCAN_MERGE_FANIN];
            size_t n = 0;
            for(; n < SEADER_UHF_SCAN_MERGE_FANIN && source_offset < s->end; n++) {
                /* Records carry their own CRC and the finished run is verified whole. */
                status = seader_uhf_scan_run_header(&source_io, source_offset, &runs[n]);
                if(status != SeaderUhfScanOk) break;
                source_offset = runs[n].next_offset;
            }
            if(status != SeaderUhfScanOk) break;
            if(!storage_file_seek(target, output_offset, true)) {
                status = SeaderUhfScanIoError;
                break;
            }
            target_ctx.position = output_offset;
            SeaderUhfScanRun merged;
            status = seader_uhf_scan_merge_group(
                &source_io, runs, n, &target_io, output_offset, workspace, &merged);
            if(status != SeaderUhfScanOk) break;
            output_offset = merged.next_offset;
            output_runs++;
            output_count = merged.count;
            output_reads += merged.reads;
        }
        if(source_ctx.cancelled) status = SeaderUhfScanCancelled;
        if(status == SeaderUhfScanOk && output_reads != s->committed_reads)
            status = SeaderUhfScanCorrupt;
        if(status == SeaderUhfScanOk && !storage_file_sync(target)) status = SeaderUhfScanIoError;
        storage_file_close(target);
        storage_file_free(target);
        if(status != SeaderUhfScanOk) {
            storage_common_remove(s->storage, s->data_path[destination]);
            return status;
        }
        uint8_t previous_id = s->active_id;
        uint32_t previous_end = s->end, previous_runs = s->run_count;
        s->active_id = destination;
        s->end = output_offset;
        s->run_count = output_runs;
        if(!manifest_write(s)) {
            s->active_id = previous_id;
            s->end = previous_end;
            s->run_count = previous_runs;
            return SeaderUhfScanIoError;
        }
        storage_file_close(s->active);
        storage_common_remove(s->storage, s->data_path[destination ^ 1u]);
        if(!open_file(s->active, s->data_path[destination], FSAM_READ_WRITE, FSOM_OPEN_EXISTING)) {
            s->requires_recovery = true;
            return SeaderUhfScanIoError;
        }
        if(output_runs == 1) {
            s->base_bytes = output_offset;
            s->base_count = output_count;
        }
    }
    return SeaderUhfScanOk;
}

bool seader_uhf_scan_file_needs_compaction(const SeaderUhfScanFile* s) {
    return s && s->run_count >= SEADER_UHF_SCAN_MERGE_FANIN;
}

SeaderUhfScanStatus seader_uhf_scan_file_compact(
    SeaderUhfScanFile* s,
    SeaderUhfScanTable* table,
    SeaderUhfScanProgress progress,
    void* progress_context) {
    if(!s || !table || table->used || s->complete || s->processing) return SeaderUhfScanInvalid;
    if(s->requires_recovery) return SeaderUhfScanIoError;
    return merge_runs(s, (SeaderUhfScanMergeWorkspace*)table, progress, progress_context, 1000);
}

void seader_uhf_scan_file_base(const SeaderUhfScanFile* s, uint32_t* tags, uint32_t* bytes) {
    if(tags) *tags = s ? s->base_count : 0;
    if(bytes) *bytes = s ? s->base_bytes : 0;
}

SeaderUhfScanStatus seader_uhf_scan_file_finish(
    SeaderUhfScanFile* s,
    SeaderUhfScanTable* table,
    SeaderUhfScanProgress progress,
    void* progress_context) {
    if(!s || !table) return SeaderUhfScanInvalid;
    if(s->requires_recovery) return SeaderUhfScanIoError;
    if(s->complete) return SeaderUhfScanOk;
    if(!s->processing && table->used) {
        SeaderUhfScanStatus status = seader_uhf_scan_file_append_table(s, table, 0);
        if(status != SeaderUhfScanOk) return status;
    }
    if(!s->processing) {
        s->processing = true;
        if(!manifest_write(s)) return SeaderUhfScanIoError;
    }
    SeaderUhfScanStatus status =
        merge_runs(s, (SeaderUhfScanMergeWorkspace*)table, progress, progress_context, 700);
    if(status == SeaderUhfScanOk) status = index_walk(s, false, progress, progress_context);
    if(status != SeaderUhfScanOk) return status;
    s->complete = true;
    if(!manifest_write(s)) {
        s->complete = false;
        return SeaderUhfScanIoError;
    }
    if(progress) progress(progress_context, 1000);
    return SeaderUhfScanOk;
}

void seader_uhf_scan_file_totals(
    const SeaderUhfScanFile* s,
    uint64_t* committed_reads,
    uint32_t* unique_epcs,
    uint32_t* log_bytes,
    bool* complete,
    bool* incomplete) {
    if(!s) return;
    if(committed_reads) *committed_reads = s->committed_reads;
    if(unique_epcs) *unique_epcs = s->complete ? s->unique : 0;
    if(log_bytes) *log_bytes = s->log_bytes;
    if(complete) *complete = s->complete;
    if(incomplete) *incomplete = s->incomplete;
}

SeaderUhfScanStatus
    seader_uhf_scan_file_get_row(SeaderUhfScanFile* s, uint32_t row, SeaderUhfScanRecord* record) {
    if(!s || !record || !s->complete || row >= s->unique) return SeaderUhfScanInvalid;
    File* index = storage_file_alloc(s->storage);
    if(!open_file(index, s->index_path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(index);
        return SeaderUhfScanIoError;
    }
    uint8_t encoded[4];
    bool ok = storage_file_seek(index, (row / 16u) * 4u, true) &&
              storage_file_read(index, encoded, 4) == 4;
    storage_file_close(index);
    storage_file_free(index);
    if(!ok) return SeaderUhfScanIoError;
    uint32_t offset = get32(encoded);
    FileIo ctx = {.file = s->active, .position = (uint32_t)storage_file_tell(s->active)};
    SeaderUhfScanIo io = make_io(&ctx);
    for(uint32_t i = (row / 16u) * 16u; i <= row; i++) {
        uint32_t next;
        SeaderUhfScanStatus status = seader_uhf_scan_record_at(&io, offset, record, &next);
        if(status != SeaderUhfScanOk) return status;
        offset = next;
    }
    return SeaderUhfScanOk;
}

bool seader_uhf_scan_file_get_tid(
    SeaderUhfScanFile* s,
    uint32_t row,
    uint8_t out[32],
    uint8_t* length) {
    if(!s || !out || !length || !s->complete || row >= s->unique ||
       !storage_file_exists(s->storage, s->tid_path))
        return false;
    File* file = storage_file_alloc(s->storage);
    bool ok = open_file(file, s->tid_path, FSAM_READ, FSOM_OPEN_EXISTING);
    uint8_t record[40];
    uint64_t offset = (uint64_t)row * sizeof(record);
    if(ok) {
        ok = offset + sizeof(record) <= storage_file_size(file) &&
             storage_file_seek(file, (uint32_t)offset, true) &&
             storage_file_read(file, record, sizeof(record)) == sizeof(record);
        storage_file_close(file);
    }
    storage_file_free(file);
    if(!ok || get32(record) != row || record[4] == 0 || record[4] > 32) return false;
    uint16_t expected = (uint16_t)record[37] | ((uint16_t)record[38] << 8);
    if(crc16(record, 37) != expected) return false;
    *length = record[4];
    memcpy(out, record + 5, *length);
    return true;
}

bool seader_uhf_scan_file_set_tid(
    SeaderUhfScanFile* s,
    uint32_t row,
    const uint8_t* tid,
    size_t length) {
    if(!s || !tid || !length || length > 32 || !s->complete || s->saved || row >= s->unique ||
       (uint64_t)row * 40u > UINT32_MAX - 40u)
        return false;
    uint8_t record[40] = {0};
    put32(record, row);
    record[4] = (uint8_t)length;
    memcpy(record + 5, tid, length);
    uint16_t crc = crc16(record, 37);
    record[37] = (uint8_t)crc;
    record[38] = (uint8_t)(crc >> 8);
    File* file = storage_file_alloc(s->storage);
    bool ok = open_file(file, s->tid_path, FSAM_READ_WRITE, FSOM_OPEN_ALWAYS);
    if(ok) {
        ok = storage_file_seek(file, row * 40u, true) &&
             storage_file_write(file, record, sizeof(record)) == sizeof(record) &&
             storage_file_sync(file);
        storage_file_close(file);
    }
    storage_file_free(file);
    return ok;
}

bool seader_uhf_scan_file_save(SeaderUhfScanFile* s, const char* destination) {
    if(!s || !s->complete || s->saved || s->requires_recovery || !destination) return false;
    char index_destination[PATH_BYTES], marker_destination[PATH_BYTES];
    char tid_destination[PATH_BYTES];
    if(!path_make(index_destination, sizeof(index_destination), destination, ".idx") ||
       !path_make(marker_destination, sizeof(marker_destination), destination, ".meta") ||
       !path_make(tid_destination, sizeof(tid_destination), destination, ".tid"))
        return false;
    if(storage_file_exists(s->storage, destination) ||
       storage_file_exists(s->storage, index_destination) ||
       storage_file_exists(s->storage, marker_destination) ||
       storage_file_exists(s->storage, tid_destination))
        return false;
    uint32_t index_crc = 0;
    File* file = storage_file_alloc(s->storage);
    bool ok = open_file(file, s->index_path, FSAM_READ, FSOM_OPEN_EXISTING);
    if(ok) {
        ok = file_crc32(file, &index_crc);
        storage_file_close(file);
    }
    bool have_tid = storage_file_exists(s->storage, s->tid_path);
    if(ok) ok = storage_file_sync(s->active);
    /* The marker goes first: a saved list is the marker plus the files it names. The files are
       then moved, not copied, so saving costs the same for any list size. */
    if(ok) {
        ok = open_file(file, marker_destination, FSAM_WRITE, FSOM_CREATE_NEW);
        if(ok) {
            uint8_t data[40] = {0};
            memcpy(data, "SSV2", 4);
            put32(data + 4, s->unique);
            put32(data + 8, (uint32_t)s->committed_reads);
            put32(data + 12, (uint32_t)(s->committed_reads >> 32));
            put32(data + 16, s->end);
            data[20] = have_tid ? 1 : 0;
            // Lists saved before this byte was written read back as complete.
            data[21] = s->incomplete ? 1 : 0;
            put32(data + 24, index_crc);
            put32(data + 28, crc32(data, 28));
            ok = storage_file_write(file, data, sizeof(data)) == sizeof(data) &&
                 storage_file_sync(file);
            storage_file_close(file);
        }
    }
    storage_file_free(file);
    if(!ok) {
        storage_common_remove(s->storage, marker_destination);
        return false;
    }
    storage_file_close(s->active);
    /* The data file moves last and is the commit. A power cut before it leaves the working
       scan recoverable (its index is rebuilt; TIDs already moved are read again). A cut
       after it leaves a whole saved list. */
    bool moved_tid = have_tid &&
                     storage_common_rename(s->storage, s->tid_path, tid_destination) == FSE_OK;
    bool moved_index = moved_tid == have_tid &&
                       storage_common_rename(s->storage, s->index_path, index_destination) ==
                           FSE_OK;
    ok = moved_index &&
         storage_common_rename(s->storage, s->data_path[s->active_id], destination) == FSE_OK;
    if(!ok) {
        /* Put back what moved so the working scan is whole again. */
        if(moved_index) storage_common_rename(s->storage, index_destination, s->index_path);
        if(moved_tid) storage_common_rename(s->storage, tid_destination, s->tid_path);
        storage_common_remove(s->storage, marker_destination);
        if(!open_file(s->active, s->data_path[s->active_id], FSAM_READ_WRITE, FSOM_OPEN_EXISTING))
            s->requires_recovery = true;
        return false;
    }
    storage_common_remove(s->storage, s->manifest_path);
    snprintf(s->data_path[s->active_id], PATH_BYTES, "%s", destination);
    snprintf(s->index_path, PATH_BYTES, "%s", index_destination);
    snprintf(s->tid_path, PATH_BYTES, "%s", tid_destination);
    s->saved = true;
    /* The saved copy is committed even if reopening it for browsing fails. */
    open_file(s->active, destination, FSAM_READ_WRITE, FSOM_OPEN_EXISTING);
    return true;
}
