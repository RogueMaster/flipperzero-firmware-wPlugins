#include "include/domain/habit.h"
#include "include/persistence/habit_store.h"
#include "include/ports/hf_store_port.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define HABITFLOW_BIN "/ext/apps_data/habitflow/habitflow.bin"
#define HABITFLOW_BIN_TMP HABITFLOW_BIN ".tmp"
#define HABITFLOW_BIN_BAD HABITFLOW_BIN ".bad"
#define HABITFLOW_BIN_BAD1 HABITFLOW_BIN ".bad1"

#define FAKE_MAX_FILES 16
#define FAKE_MAX_PATH 64
#define FAKE_MAX_DATA 512

typedef struct {
    char path[FAKE_MAX_PATH];
    uint8_t data[FAKE_MAX_DATA];
    size_t len;
    bool used;
} FakeFile;

typedef struct {
    FakeFile files[FAKE_MAX_FILES];
    // A rename crashes right after removing the destination, mirroring the firmware's
    // non-atomic rename (remove destination, copy, remove source) stopping before any
    // copy starts: the destination ends up missing, the source untouched.
    bool crash_rename_after_remove;
    // A rename crashes mid-copy: the destination gets only half the source's bytes, and
    // the source (only removed once the copy fully succeeds) is left untouched.
    bool crash_rename_after_partial_copy;
    // Any rename targeting this path fails outright (nothing removed or written), so a
    // specific rename call can be made to fail without affecting an earlier one in the
    // same load, e.g. a quarantine that succeeds followed by a promote that doesn't.
    const char *fail_rename_to;
    // A write still truncates its target (FSOM_CREATE_ALWAYS truncates on open, before any
    // bytes are written) but then reports failure, mirroring a disk error mid-write.
    bool fail_write;
} FakeFs;

static FakeFile *fake_find(FakeFs *fs, const char *path) {
    for (int i = 0; i < FAKE_MAX_FILES; i++) {
        if (fs->files[i].used && strcmp(fs->files[i].path, path) == 0) {
            return &fs->files[i];
        }
    }
    return NULL;
}

static FakeFile *fake_slot(FakeFs *fs, const char *path) {
    FakeFile *existing = fake_find(fs, path);
    if (existing) {
        return existing;
    }
    for (int i = 0; i < FAKE_MAX_FILES; i++) {
        if (!fs->files[i].used) {
            fs->files[i].used = true;
            snprintf(fs->files[i].path, sizeof(fs->files[i].path), "%s", path);
            fs->files[i].len = 0;
            return &fs->files[i];
        }
    }
    return NULL;
}

static HfPathStat fake_stat(void *self, const char *path) {
    return fake_find((FakeFs *)self, path) ? HfPathOk : HfPathMissing;
}

static size_t fake_read(void *self, const char *path, uint8_t *buf, size_t cap) {
    const FakeFile *f = fake_find((FakeFs *)self, path);
    if (!f || f->len > cap) {
        return 0;
    }
    memcpy(buf, f->data, f->len);
    return f->len;
}

static bool fake_write(void *self, const char *path, const uint8_t *data, size_t len) {
    FakeFs *fs = self;
    FakeFile *f = fake_slot(fs, path);
    if (!f) {
        return false;
    }
    f->len = 0; // FSOM_CREATE_ALWAYS truncates on open, before any bytes are written
    if (fs->fail_write || len > FAKE_MAX_DATA) {
        return false;
    }
    memcpy(f->data, data, len);
    f->len = len;
    return true;
}

static bool fake_remove(void *self, const char *path) {
    FakeFile *f = fake_find((FakeFs *)self, path);
    if (f) {
        f->used = false;
    }
    return true;
}

static bool fake_rename(void *self, const char *old_path, const char *new_path) {
    FakeFs *fs = self;
    if (fs->fail_rename_to && strcmp(new_path, fs->fail_rename_to) == 0) {
        return false;
    }
    const FakeFile *src = fake_find(fs, old_path);
    if (!src) {
        return false;
    }
    fake_remove(fs, new_path);
    if (fs->crash_rename_after_remove) {
        return false;
    }
    FakeFile *dst = fake_slot(fs, new_path);
    if (!dst) {
        return false;
    }
    if (fs->crash_rename_after_partial_copy) {
        size_t partial = src->len / 2;
        memcpy(dst->data, src->data, partial);
        dst->len = partial;
        return false;
    }
    memcpy(dst->data, src->data, src->len);
    dst->len = src->len;
    fake_remove(fs, old_path);
    return true;
}

static bool fake_mkdir(void *self, const char *path) {
    (void)self;
    (void)path;
    return true;
}

static HfStorePort fake_port(FakeFs *fs) {
    return (HfStorePort){
        .self = fs,
        .stat = fake_stat,
        .read = fake_read,
        .write = fake_write,
        .rename = fake_rename,
        .remove = fake_remove,
        .mkdir = fake_mkdir,
    };
}

static void fake_seed(FakeFs *fs, const char *path, const uint8_t *data, size_t len) {
    FakeFile *f = fake_slot(fs, path);
    memcpy(f->data, data, len);
    f->len = len;
}

static Habit make_habit(const char *name) {
    Habit h;
    hf_habit_set_defaults(&h, name);
    return h;
}

// (a) corrupt data survives a later user save: the original bytes end up in .bad, and the
// live file holds only the new data.
static void test_corrupt_survives_next_save(void) {
    FakeFs fs = {0};
    const uint8_t garbage[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    fake_seed(&fs, HABITFLOW_BIN, garbage, sizeof(garbage));
    HfStorePort port = fake_port(&fs);

    HabitStore store;
    char notice[256];
    assert(habit_store_load(&port, &store, notice, sizeof(notice)) == HfStoreLoadCorrupt);
    assert(store.habit_count == 0);
    assert(fake_find(&fs, HABITFLOW_BIN) == NULL);
    assert(fake_find(&fs, HABITFLOW_BIN_BAD) != NULL);

    Habit h = make_habit("Run");
    assert(habit_store_add(&port, &store, &h));

    FakeFile *bad = fake_find(&fs, HABITFLOW_BIN_BAD);
    assert(bad && bad->len == sizeof(garbage) && memcmp(bad->data, garbage, sizeof(garbage)) == 0);

    HabitStore reloaded;
    char notice2[256];
    assert(habit_store_load(&port, &reloaded, notice2, sizeof(notice2)) == HfStoreLoadOk);
    assert(reloaded.habit_count == 1);
    assert(strcmp(reloaded.habits[0].name, "Run") == 0);
}

// (b) a missing file is not an error, and loading it writes nothing at all.
static void test_missing_writes_nothing(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);

    HabitStore store;
    char notice[256];
    assert(habit_store_load(&port, &store, notice, sizeof(notice)) == HfStoreLoadMissing);
    assert(store.habit_count == 0);
    assert(notice[0] == '\0');
    for (int i = 0; i < FAKE_MAX_FILES; i++) {
        assert(!fs.files[i].used);
    }
}

// (c) a save that crashes right after the destination is removed (rename's first step,
// per hf_store_port.h) is recovered from the still-intact temp file on the next load.
static void test_recovers_from_interrupted_save(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);

    HabitStore store;
    habit_store_init(&store);
    store.habits[0] = make_habit("Run");
    store.habits[1] = make_habit("Read");
    store.habit_count = 2;
    assert(habit_store_save(&port, &store));

    store.habits[2] = make_habit("Gym");
    store.habit_count = 3;
    fs.crash_rename_after_remove = true;
    assert(!habit_store_save(&port, &store));
    // cppcheck-suppress redundantAssignment ; read by fake_rename through the port's
    // function pointer, which cppcheck can't trace.
    fs.crash_rename_after_remove = false;

    assert(fake_find(&fs, HABITFLOW_BIN) == NULL);
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) != NULL);

    HabitStore recovered;
    char notice[256];
    assert(habit_store_load(&port, &recovered, notice, sizeof(notice)) == HfStoreLoadOk);
    assert(recovered.habit_count == 3);
    assert(strcmp(recovered.habits[2].name, "Gym") == 0);
    assert(fake_find(&fs, HABITFLOW_BIN) != NULL);
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) == NULL);
}

// (d) a second corruption keeps the first .bad instead of overwriting it.
static void test_second_corruption_keeps_first_backup(void) {
    FakeFs fs = {0};
    const uint8_t first_garbage[4] = {0xAA, 0xBB, 0xCC, 0xDD};
    fake_seed(&fs, HABITFLOW_BIN, first_garbage, sizeof(first_garbage));
    HfStorePort port = fake_port(&fs);

    HabitStore store;
    char notice[256];
    assert(habit_store_load(&port, &store, notice, sizeof(notice)) == HfStoreLoadCorrupt);
    assert(fake_find(&fs, HABITFLOW_BIN_BAD) != NULL);

    const uint8_t second_garbage[4] = {0x11, 0x22, 0x33, 0x44};
    fake_seed(&fs, HABITFLOW_BIN, second_garbage, sizeof(second_garbage));

    HabitStore store2;
    char notice2[256];
    assert(habit_store_load(&port, &store2, notice2, sizeof(notice2)) == HfStoreLoadCorrupt);

    FakeFile *bad = fake_find(&fs, HABITFLOW_BIN_BAD);
    FakeFile *bad1 = fake_find(&fs, HABITFLOW_BIN_BAD1);
    assert(bad && memcmp(bad->data, first_garbage, sizeof(first_garbage)) == 0);
    assert(bad1 && memcmp(bad1->data, second_garbage, sizeof(second_garbage)) == 0);
}

// (e) a non-missing stat error blocks saves and never attempts a quarantine rename.
static HfPathStat error_stat(void *self, const char *path) {
    if (strcmp(path, HABITFLOW_BIN) == 0) {
        return HfPathError;
    }
    return fake_stat(self, path);
}

static void test_stat_error_blocks_without_quarantine(void) {
    FakeFs fs = {0};
    const uint8_t garbage[4] = {1, 2, 3, 4};
    fake_seed(&fs, HABITFLOW_BIN, garbage, sizeof(garbage));
    HfStorePort port = fake_port(&fs);
    port.stat = error_stat;

    HabitStore store;
    char notice[256];
    assert(habit_store_load(&port, &store, notice, sizeof(notice)) == HfStoreLoadStatError);
    assert(notice[0] != '\0');
    assert(fake_find(&fs, HABITFLOW_BIN_BAD) == NULL);

    Habit h = make_habit("Run");
    assert(!habit_store_add(&port, &store, &h));
}

static void backup_slot_path(int slot, char *out, size_t out_size) {
    if (slot == 0) {
        snprintf(out, out_size, "%s", HABITFLOW_BIN_BAD);
    } else {
        snprintf(out, out_size, "%s%d", HABITFLOW_BIN_BAD, slot);
    }
}

static void fill_all_backup_slots(FakeFs *fs) {
    const uint8_t filler[1] = {0xFF};
    for (int i = 0; i < HF_STORE_BACKUP_SLOTS; i++) {
        char path[FAKE_MAX_PATH];
        backup_slot_path(i, path, sizeof(path));
        fake_seed(fs, path, filler, sizeof(filler));
    }
}

// (f) the mid-copy crash window: a save's rename crashes after copying only half of
// `.tmp` into `bin`, leaving `bin` short and `.tmp` (only removed once the copy fully
// succeeds) still complete. Every habit must still load, and the partial `bin` bytes are
// quarantined rather than silently overwritten by promoting `.tmp` over them.
static void test_recovers_from_mid_copy_crash(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);

    HabitStore store;
    habit_store_init(&store);
    store.habits[0] = make_habit("Run");
    store.habits[1] = make_habit("Read");
    store.habits[2] = make_habit("Gym");
    store.habit_count = 3;
    assert(habit_store_save(&port, &store));

    store.habits[2] = make_habit("Yoga");
    fs.crash_rename_after_partial_copy = true;
    assert(!habit_store_save(&port, &store));
    // cppcheck-suppress redundantAssignment ; read by fake_rename through the port's
    // function pointer, which cppcheck can't trace.
    fs.crash_rename_after_partial_copy = false;

    HabitStore recovered;
    char notice[256];
    assert(habit_store_load(&port, &recovered, notice, sizeof(notice)) == HfStoreLoadOk);
    assert(recovered.habit_count == 3);
    assert(strcmp(recovered.habits[0].name, "Run") == 0);
    assert(strcmp(recovered.habits[1].name, "Read") == 0);
    assert(strcmp(recovered.habits[2].name, "Yoga") == 0);

    assert(fake_find(&fs, HABITFLOW_BIN_BAD) != NULL);
    assert(fake_find(&fs, HABITFLOW_BIN) != NULL);
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) == NULL);
}

// (g) `bin` is unreadable and `.tmp` would rescue it, but every backup slot is already
// taken: `bin` must be left exactly as the crash left it (never overwritten by the
// promote), the session still recovers from `.tmp`, and saves are blocked, just like the
// plain all-slots-taken case with no `.tmp` involved.
static void test_bin_unreadable_tmp_rescues_but_no_free_slot(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    fill_all_backup_slots(&fs);

    HabitStore store;
    habit_store_init(&store);
    store.habits[0] = make_habit("Run");
    store.habit_count = 1;
    assert(habit_store_save(&port, &store));

    store.habits[1] = make_habit("Read");
    store.habit_count = 2;
    fs.crash_rename_after_partial_copy = true;
    assert(!habit_store_save(&port, &store));
    // cppcheck-suppress redundantAssignment ; read by fake_rename through the port's
    // function pointer, which cppcheck can't trace.
    fs.crash_rename_after_partial_copy = false;

    HabitStore recovered;
    char notice[256];
    HfStoreLoadStatus status = habit_store_load(&port, &recovered, notice, sizeof(notice));
    assert(status == HfStoreLoadCorrupt);
    assert(recovered.habit_count == 2);
    assert(strcmp(recovered.habits[1].name, "Read") == 0);
    assert(notice[0] != '\0');

    assert(fake_find(&fs, HABITFLOW_BIN) != NULL);
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) != NULL);

    Habit h = make_habit("Gym");
    assert(!habit_store_add(&port, &recovered, &h));
}

// (h) bin missing, .tmp decodes, but the load's own promote rename fails: the recovered
// data is used for this session, but saving must be blocked -- otherwise the very next
// save would overwrite .tmp, the only good copy, before it's ever confirmed safe at `bin`.
static void test_failed_promote_from_missing_bin_blocks_saves(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);

    HabitStore store;
    habit_store_init(&store);
    store.habits[0] = make_habit("Run");
    store.habit_count = 1;
    assert(habit_store_save(&port, &store));

    // A second save's rename crashes right after removing the destination, leaving `bin`
    // missing and `.tmp` (the source, untouched until a full copy) as the only good copy.
    store.habits[0] = make_habit("Read");
    fs.crash_rename_after_remove = true;
    assert(!habit_store_save(&port, &store));
    // cppcheck-suppress redundantAssignment ; read by fake_rename through the port's
    // function pointer, which cppcheck can't trace.
    fs.crash_rename_after_remove = false;

    assert(fake_find(&fs, HABITFLOW_BIN) == NULL);
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) != NULL);

    // The load's own attempt to promote .tmp over the missing `bin` then fails too.
    fs.fail_rename_to = HABITFLOW_BIN;
    HabitStore recovered;
    char notice[256];
    HfStoreLoadStatus status = habit_store_load(&port, &recovered, notice, sizeof(notice));
    // cppcheck-suppress redundantAssignment ; read by fake_rename through the port's
    // function pointer, which cppcheck can't trace.
    fs.fail_rename_to = NULL;

    assert(status == HfStoreLoadCorrupt);
    assert(recovered.habit_count == 1);
    assert(strcmp(recovered.habits[0].name, "Read") == 0);
    assert(notice[0] != '\0');

    const FakeFile *tmp_before = fake_find(&fs, HABITFLOW_BIN_TMP);
    assert(tmp_before != NULL);
    const size_t tmp_len_before = tmp_before->len;

    Habit h = make_habit("Read");
    assert(!habit_store_add(&port, &recovered, &h));

    // Blocked before it ever touched disk: .tmp -- the only good copy -- is untouched.
    const FakeFile *tmp_after = fake_find(&fs, HABITFLOW_BIN_TMP);
    assert(tmp_after != NULL && tmp_after->len == tmp_len_before);
}

// (i) bin is unreadable, .tmp decodes and bin is successfully quarantined, but restoring
// .tmp over the now-vacated slot then fails too: still block saves rather than assume the
// disk ended up in a safe state.
static void test_failed_promote_after_quarantine_blocks_saves(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);

    HabitStore store;
    habit_store_init(&store);
    store.habits[0] = make_habit("Run");
    store.habit_count = 1;
    assert(habit_store_save(&port, &store));

    // `.tmp` still holds a complete, valid copy (as if a save had written it and then
    // crashed before promoting), while `bin` is separately unreadable.
    const FakeFile *bin = fake_find(&fs, HABITFLOW_BIN);
    fake_seed(&fs, HABITFLOW_BIN_TMP, bin->data, bin->len);
    const uint8_t garbage[4] = {1, 2, 3, 4};
    fake_seed(&fs, HABITFLOW_BIN, garbage, sizeof(garbage));

    // The quarantine rename (bin -> .bad) must succeed; only the later promote rename
    // (.tmp -> bin) fails.
    fs.fail_rename_to = HABITFLOW_BIN;
    HabitStore recovered;
    char notice[256];
    HfStoreLoadStatus status = habit_store_load(&port, &recovered, notice, sizeof(notice));
    // cppcheck-suppress redundantAssignment ; read by fake_rename through the port's
    // function pointer, which cppcheck can't trace.
    fs.fail_rename_to = NULL;

    assert(status == HfStoreLoadCorrupt);
    assert(recovered.habit_count == 1);
    assert(strcmp(recovered.habits[0].name, "Run") == 0);
    assert(notice[0] != '\0');

    FakeFile *bad = fake_find(&fs, HABITFLOW_BIN_BAD);
    assert(bad && bad->len == sizeof(garbage) && memcmp(bad->data, garbage, sizeof(garbage)) == 0);
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) != NULL);

    Habit h = make_habit("Read");
    assert(!habit_store_add(&port, &recovered, &h));
}

// (j) a .tmp that exists but can't be read (a read error, not just a decode failure) must
// not be treated as absent: block saves and never attempt a quarantine rename.
static size_t no_read(void *self, const char *path, uint8_t *buf, size_t cap) {
    if (strcmp(path, HABITFLOW_BIN_TMP) == 0) {
        return 0;
    }
    return fake_read(self, path, buf, cap);
}

static void test_tmp_read_error_blocks_without_quarantine(void) {
    FakeFs fs = {0};
    const uint8_t garbage[4] = {1, 2, 3, 4};
    fake_seed(&fs, HABITFLOW_BIN, garbage, sizeof(garbage));
    const uint8_t tmp_bytes[4] = {5, 6, 7, 8};
    fake_seed(&fs, HABITFLOW_BIN_TMP, tmp_bytes, sizeof(tmp_bytes));
    HfStorePort port = fake_port(&fs);
    port.read = no_read;

    HabitStore store;
    char notice[256];
    HfStoreLoadStatus status = habit_store_load(&port, &store, notice, sizeof(notice));
    assert(status == HfStoreLoadStatError);
    assert(store.save_blocked);
    assert(notice[0] != '\0');
    assert(fake_find(&fs, HABITFLOW_BIN_BAD) == NULL);
    assert(fake_find(&fs, HABITFLOW_BIN) != NULL);
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) != NULL);

    Habit h = make_habit("Run");
    assert(!habit_store_add(&port, &store, &h));
}

// (k) same as (j), but `bin` is missing rather than merely unreadable.
static void test_tmp_read_error_with_missing_bin_blocks(void) {
    FakeFs fs = {0};
    const uint8_t tmp_bytes[4] = {5, 6, 7, 8};
    fake_seed(&fs, HABITFLOW_BIN_TMP, tmp_bytes, sizeof(tmp_bytes));
    HfStorePort port = fake_port(&fs);
    port.read = no_read;

    HabitStore store;
    char notice[256];
    HfStoreLoadStatus status = habit_store_load(&port, &store, notice, sizeof(notice));
    assert(status == HfStoreLoadStatError);
    assert(store.save_blocked);
    assert(notice[0] != '\0');
    assert(fake_find(&fs, HABITFLOW_BIN) == NULL);
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) != NULL);

    Habit h = make_habit("Run");
    assert(!habit_store_add(&port, &store, &h));
}

// (l) hole 1, the exact reported sequence: a save's rename fails right after removing
// `bin`, leaving `.tmp` as the only good copy; a *later* save's own write to `.tmp` then
// fails outright (after truncating it). `bin` must already have been confirmed good --
// by promoting the still-good `.tmp` -- before that failing write ever risks it, so the
// habits survive regardless of what the failed write does to `.tmp`.
static void test_save_promotes_tmp_before_risking_it_on_a_failed_write(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);

    HabitStore store;
    habit_store_init(&store);
    store.habits[0] = make_habit("Run");
    store.habits[1] = make_habit("Read");
    store.habits[2] = make_habit("Gym");
    store.habit_count = 3;
    assert(habit_store_save(&port, &store));

    // A second save's rename fails right after removing `bin`: `.tmp` (this same 3-habit
    // data) is now the only good copy.
    fs.crash_rename_after_remove = true;
    assert(!habit_store_save(&port, &store));
    // cppcheck-suppress redundantAssignment ; read by fake_rename through the port's
    // function pointer, which cppcheck can't trace.
    fs.crash_rename_after_remove = false;
    assert(fake_find(&fs, HABITFLOW_BIN) == NULL);
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) != NULL);

    // A third save's own write to `.tmp` fails outright, after truncating it.
    fs.fail_write = true;
    assert(!habit_store_save(&port, &store));
    // cppcheck-suppress redundantAssignment ; read by fake_write through the port's
    // function pointer, which cppcheck can't trace.
    fs.fail_write = false;

    HabitStore recovered;
    char notice[256];
    assert(habit_store_load(&port, &recovered, notice, sizeof(notice)) == HfStoreLoadOk);
    assert(recovered.habit_count == 3);
    assert(strcmp(recovered.habits[0].name, "Run") == 0);
    assert(strcmp(recovered.habits[1].name, "Read") == 0);
    assert(strcmp(recovered.habits[2].name, "Gym") == 0);
}

// (m) hole 2, part 1: a read that returns fewer bytes than the file actually holds
// without itself signalling failure (as an uncorrected mid-file disk error would look) is
// still just a decode failure for `.tmp` -- `bin`, separately corrupt, is quarantined
// exactly as if `.tmp` had never been consulted at all.
static size_t short_read(void *self, const char *path, uint8_t *buf, size_t cap) {
    if (strcmp(path, HABITFLOW_BIN_TMP) != 0) {
        return fake_read(self, path, buf, cap);
    }
    size_t n = fake_read(self, path, buf, cap);
    return n > 4 ? n / 2 : n;
}

static void test_tmp_short_read_with_corrupt_bin_still_quarantines_bin(void) {
    FakeFs fs = {0};
    HfStorePort setup_port = fake_port(&fs);

    HabitStore seed;
    habit_store_init(&seed);
    seed.habits[0] = make_habit("Run");
    seed.habit_count = 1;
    assert(habit_store_save(&setup_port, &seed));

    // `.tmp` gets a valid, complete copy (as if left over from an earlier save), while
    // `bin` is separately corrupt.
    const FakeFile *bin = fake_find(&fs, HABITFLOW_BIN);
    fake_seed(&fs, HABITFLOW_BIN_TMP, bin->data, bin->len);
    const uint8_t garbage[4] = {1, 2, 3, 4};
    fake_seed(&fs, HABITFLOW_BIN, garbage, sizeof(garbage));

    HfStorePort port = fake_port(&fs);
    port.read = short_read;

    HabitStore store;
    char notice[256];
    HfStoreLoadStatus status = habit_store_load(&port, &store, notice, sizeof(notice));
    assert(status == HfStoreLoadCorrupt);
    assert(store.habit_count == 0); // `.tmp`'s short read didn't decode, so no rescue
    assert(notice[0] != '\0');

    const FakeFile *bad = fake_find(&fs, HABITFLOW_BIN_BAD);
    assert(bad && bad->len == sizeof(garbage) && memcmp(bad->data, garbage, sizeof(garbage)) == 0);
}

// (n) hole 2, part 2: `bin` is missing and `.tmp` exists but only short-reads (so it
// doesn't decode) -- it must be quarantined, not silently discarded as if nothing had
// ever been saved.
static void test_tmp_short_read_with_missing_bin_quarantines_tmp(void) {
    FakeFs fs = {0};
    HfStorePort setup_port = fake_port(&fs);

    HabitStore seed;
    habit_store_init(&seed);
    seed.habits[0] = make_habit("Run");
    seed.habit_count = 1;
    assert(habit_store_save(&setup_port, &seed));

    const FakeFile *bin = fake_find(&fs, HABITFLOW_BIN);
    const size_t bin_len = bin->len;
    uint8_t bin_bytes[FAKE_MAX_DATA];
    memcpy(bin_bytes, bin->data, bin_len);
    fake_seed(&fs, HABITFLOW_BIN_TMP, bin_bytes, bin_len);
    fake_remove(&fs, HABITFLOW_BIN);

    HfStorePort port = fake_port(&fs);
    port.read = short_read;

    HabitStore store;
    char notice[256];
    HfStoreLoadStatus status = habit_store_load(&port, &store, notice, sizeof(notice));
    assert(status == HfStoreLoadCorrupt);
    assert(store.habit_count == 0);
    assert(notice[0] != '\0');

    const FakeFile *bad = fake_find(&fs, HABITFLOW_BIN_BAD);
    assert(bad != NULL);
    assert(bad->len == bin_len && memcmp(bad->data, bin_bytes, bin_len) == 0);
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) == NULL);

    // The quarantine freed `.tmp`'s path (there was a slot for it), so a fresh save is
    // allowed, same as after a corrupt `bin` is successfully quarantined.
    Habit h = make_habit("Read");
    assert(habit_store_add(&port, &store, &h));

    HabitStore reloaded;
    char notice2[256];
    assert(habit_store_load(&port, &reloaded, notice2, sizeof(notice2)) == HfStoreLoadOk);
    assert(reloaded.habit_count == 1);
    assert(strcmp(reloaded.habits[0].name, "Read") == 0);
}

static void __attribute__((noinline)) dirty_stack(void) {
    volatile uint8_t junk[4096];
    for (size_t i = 0; i < sizeof(junk); i++) {
        junk[i] = 0xFF;
    }
}

static bool habits_equal(const Habit *a, const Habit *b) {
    return memcmp(a, b, sizeof(*a)) == 0;
}

static bool is_zeroed(const void *p, size_t len) {
    const uint8_t *bytes = p;
    for (size_t i = 0; i < len; i++) {
        if (bytes[i] != 0) {
            return false;
        }
    }
    return true;
}

static Habit full_habit(void) {
    Habit h = {0};
    memcpy(h.name, "Meditate daily", 15);
    h.streak = 7;
    h.max_streak = 9;
    h.completed_today = true;
    const uint8_t history[HF_HISTORY_DAYS] = {1, 0, 1, 1, 0, 1, 1};
    memcpy(h.history, history, sizeof(history));
    h.goal_days = 30;
    h.mastered = true;
    return h;
}

static void test_every_field_survives_save_and_load(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    habit_store_init(&store);
    store.session_date_packed = 20261204u;
    store.habits[0] = full_habit();
    store.habits[1] = make_habit("Idle");
    store.habit_count = 2;
    assert(habit_store_save(&port, &store));

    HabitStore loaded;
    char notice[256];
    assert(habit_store_load(&port, &loaded, notice, sizeof(notice)) == HfStoreLoadOk);
    assert(loaded.session_date_packed == 20261204u);
    assert(loaded.habit_count == 2);
    assert(habits_equal(&loaded.habits[0], &store.habits[0]));
    assert(habits_equal(&loaded.habits[1], &store.habits[1]));
    assert(is_zeroed(&loaded.habits[2], sizeof(Habit)));
    assert(!loaded.save_blocked);
}

static void test_empty_store_survives_save_and_load(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    habit_store_init(&store);
    store.session_date_packed = 20261204u;
    assert(habit_store_save(&port, &store));

    HabitStore loaded;
    char notice[256];
    assert(habit_store_load(&port, &loaded, notice, sizeof(notice)) == HfStoreLoadOk);
    assert(loaded.habit_count == 0 && loaded.session_date_packed == 20261204u);
}

static void test_full_store_survives_save_and_load(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    habit_store_init(&store);
    for (int i = 0; i < HF_HABITS_MAX; i++) {
        char name[HF_HABIT_NAME_MAX];
        snprintf(name, sizeof(name), "Habit %d", i);
        store.habits[i] = make_habit(name);
    }
    store.habit_count = HF_HABITS_MAX;
    assert(habit_store_save(&port, &store));

    HabitStore loaded;
    char notice[256];
    assert(habit_store_load(&port, &loaded, notice, sizeof(notice)) == HfStoreLoadOk);
    assert(loaded.habit_count == HF_HABITS_MAX);
    assert(strcmp(loaded.habits[HF_HABITS_MAX - 1].name, "Habit 11") == 0);
}

static void test_loaded_name_is_always_terminated(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    habit_store_init(&store);
    memset(store.habits[0].name, 'A', HF_HABIT_NAME_MAX);
    store.habit_count = 1;
    assert(habit_store_save(&port, &store));

    HabitStore loaded;
    char notice[256];
    assert(habit_store_load(&port, &loaded, notice, sizeof(notice)) == HfStoreLoadOk);
    assert(loaded.habits[0].name[HF_HABIT_NAME_MAX - 1] == '\0');
    assert(strlen(loaded.habits[0].name) == HF_HABIT_NAME_MAX - 1);
}

static void test_loaded_goal_days_are_clamped_into_range(void) {
    static const struct {
        uint16_t saved, loaded;
    } cases[] = {
        {0, HF_DEFAULT_GOAL},           {HF_GOAL_MIN, HF_GOAL_MIN}, {HF_GOAL_MAX, HF_GOAL_MAX},
        {HF_GOAL_MAX + 1, HF_GOAL_MAX}, {UINT16_MAX, HF_GOAL_MAX},
    };
    const size_t count = sizeof(cases) / sizeof(cases[0]);
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    habit_store_init(&store);
    for (size_t i = 0; i < count; i++) {
        store.habits[i] = make_habit("Goal");
        store.habits[i].goal_days = cases[i].saved;
    }
    store.habit_count = (uint32_t)count;
    assert(habit_store_save(&port, &store));

    HabitStore loaded;
    char notice[256];
    assert(habit_store_load(&port, &loaded, notice, sizeof(notice)) == HfStoreLoadOk);
    for (size_t i = 0; i < count; i++) {
        assert(loaded.habits[i].goal_days == cases[i].loaded);
    }
}

static void test_load_resets_a_dirty_store(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    memset(&store, 0xFF, sizeof(store));
    char notice[256];
    assert(habit_store_load(&port, &store, notice, sizeof(notice)) == HfStoreLoadMissing);
    assert(store.habit_count == 0 && store.session_date_packed == 0 && !store.save_blocked);
}

static void test_load_ignores_a_zero_sized_notice_buffer(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    char notice[1] = {'X'};
    assert(habit_store_load(&port, &store, notice, 0) == HfStoreLoadMissing);
    assert(notice[0] == 'X');
}

static void test_rescued_tmp_leaves_no_stale_data_past_its_habits(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore seed;
    habit_store_init(&seed);
    seed.habits[0] = make_habit("Run");
    seed.habit_count = 1;
    assert(habit_store_save(&port, &seed));
    const FakeFile *bin = fake_find(&fs, HABITFLOW_BIN);
    fake_seed(&fs, HABITFLOW_BIN_TMP, bin->data, bin->len);
    fake_remove(&fs, HABITFLOW_BIN);

    HabitStore store;
    char notice[256];
    dirty_stack();
    assert(habit_store_load(&port, &store, notice, sizeof(notice)) == HfStoreLoadOk);
    assert(store.habit_count == 1 && !store.save_blocked);
    assert(is_zeroed(&store.habits[1], sizeof(Habit)));
}

static HfStoreLoadStatus load_garbage_bin(FakeFs *fs, char *notice, size_t notice_size,
                                          HabitStore *store) {
    const uint8_t garbage[4] = {1, 2, 3, 4};
    fake_seed(fs, HABITFLOW_BIN, garbage, sizeof(garbage));
    HfStorePort port = fake_port(fs);
    return habit_store_load(&port, store, notice, notice_size);
}

static void test_notice_names_a_kept_backup(void) {
    FakeFs fs = {0};
    HabitStore store;
    char notice[256];
    assert(load_garbage_bin(&fs, notice, sizeof(notice), &store) == HfStoreLoadCorrupt);
    assert(strstr(notice, "A copy was kept as") != NULL);
    assert(strstr(notice, HABITFLOW_BIN_BAD) != NULL);
    assert(!store.save_blocked);
}

static void test_notice_says_every_backup_slot_is_full(void) {
    FakeFs fs = {0};
    fill_all_backup_slots(&fs);
    HabitStore store;
    char notice[256];
    assert(load_garbage_bin(&fs, notice, sizeof(notice), &store) == HfStoreLoadCorrupt);
    assert(strstr(notice, "every backup slot is full") != NULL);
    assert(store.save_blocked);
}

static void test_notice_says_the_backup_could_not_be_made(void) {
    FakeFs fs = {0};
    fs.fail_rename_to = HABITFLOW_BIN_BAD;
    HabitStore store;
    char notice[256];
    assert(load_garbage_bin(&fs, notice, sizeof(notice), &store) == HfStoreLoadCorrupt);
    assert(strstr(notice, "couldn't be backed up") != NULL);
    assert(store.save_blocked);
}

static void test_save_ignores_a_garbage_tmp_next_to_a_good_bin(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    habit_store_init(&store);
    store.habits[0] = make_habit("Run");
    store.habit_count = 1;
    assert(habit_store_save(&port, &store));
    const uint8_t garbage[4] = {1, 2, 3, 4};
    fake_seed(&fs, HABITFLOW_BIN_TMP, garbage, sizeof(garbage));

    Habit h = make_habit("Read");
    assert(habit_store_add(&port, &store, &h));
    assert(!store.save_blocked);
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) == NULL);
}

static void test_save_blocks_when_promoting_tmp_fails(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    habit_store_init(&store);
    store.habits[0] = make_habit("Run");
    store.habit_count = 1;
    assert(habit_store_save(&port, &store));
    const FakeFile *bin = fake_find(&fs, HABITFLOW_BIN);
    fake_seed(&fs, HABITFLOW_BIN_TMP, bin->data, bin->len);
    fake_remove(&fs, HABITFLOW_BIN);

    fs.fail_rename_to = HABITFLOW_BIN;
    assert(!habit_store_save(&port, &store));
    // cppcheck-suppress redundantAssignment ; read by fake_rename through the port's
    // function pointer, which cppcheck can't trace.
    fs.fail_rename_to = NULL;
    assert(store.save_blocked);
    assert(!habit_store_save(&port, &store));
    assert(fake_find(&fs, HABITFLOW_BIN_TMP) != NULL);
}

static void test_save_blocks_when_tmp_is_garbage_and_bin_is_missing(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    const uint8_t garbage[4] = {1, 2, 3, 4};
    fake_seed(&fs, HABITFLOW_BIN_TMP, garbage, sizeof(garbage));
    HabitStore store;
    habit_store_init(&store);

    assert(!habit_store_save(&port, &store));
    assert(store.save_blocked);
    const FakeFile *tmp = fake_find(&fs, HABITFLOW_BIN_TMP);
    assert(tmp && tmp->len == sizeof(garbage) && memcmp(tmp->data, garbage, sizeof(garbage)) == 0);
}

static void test_add_refuses_a_thirteenth_habit(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    habit_store_init(&store);
    const Habit h = make_habit("Run");
    for (int i = 0; i < HF_HABITS_MAX; i++) {
        assert(habit_store_add(&port, &store, &h));
    }
    assert(!habit_store_add(&port, &store, &h));
    assert(store.habit_count == HF_HABITS_MAX);
}

static void test_replace_at_persists_only_a_valid_index(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    habit_store_init(&store);
    Habit run = make_habit("Run");
    assert(habit_store_add(&port, &store, &run));

    Habit read = make_habit("Read");
    assert(!habit_store_replace_at(&port, &store, 1, &read));
    assert(strcmp(store.habits[0].name, "Run") == 0);
    assert(habit_store_replace_at(&port, &store, 0, &read));

    HabitStore loaded;
    char notice[256];
    assert(habit_store_load(&port, &loaded, notice, sizeof(notice)) == HfStoreLoadOk);
    assert(loaded.habit_count == 1 && strcmp(loaded.habits[0].name, "Read") == 0);
}

static void test_delete_at_closes_the_gap_and_persists(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    habit_store_init(&store);
    const char *names[] = {"A", "B", "C", "D"};
    for (int i = 0; i < 4; i++) {
        Habit h = make_habit(names[i]);
        assert(habit_store_add(&port, &store, &h));
    }

    assert(habit_store_delete_at(&port, &store, 1));
    assert(store.habit_count == 3);
    assert(strcmp(store.habits[0].name, "A") == 0);
    assert(strcmp(store.habits[1].name, "C") == 0);
    assert(strcmp(store.habits[2].name, "D") == 0);
    assert(is_zeroed(&store.habits[3], sizeof(Habit)));

    HabitStore loaded;
    char notice[256];
    assert(habit_store_load(&port, &loaded, notice, sizeof(notice)) == HfStoreLoadOk);
    assert(loaded.habit_count == 3 && strcmp(loaded.habits[1].name, "C") == 0);
}

static void test_delete_at_rejects_an_index_past_the_end(void) {
    FakeFs fs = {0};
    HfStorePort port = fake_port(&fs);
    HabitStore store;
    habit_store_init(&store);
    assert(!habit_store_delete_at(&port, &store, 0));
    Habit h = make_habit("A");
    assert(habit_store_add(&port, &store, &h));
    assert(!habit_store_delete_at(&port, &store, 1));
    assert(store.habit_count == 1);
    assert(habit_store_delete_at(&port, &store, 0));
    assert(store.habit_count == 0);
}

int main(void) {
    test_corrupt_survives_next_save();
    test_missing_writes_nothing();
    test_recovers_from_interrupted_save();
    test_second_corruption_keeps_first_backup();
    test_stat_error_blocks_without_quarantine();
    test_recovers_from_mid_copy_crash();
    test_bin_unreadable_tmp_rescues_but_no_free_slot();
    test_failed_promote_from_missing_bin_blocks_saves();
    test_failed_promote_after_quarantine_blocks_saves();
    test_tmp_read_error_blocks_without_quarantine();
    test_tmp_read_error_with_missing_bin_blocks();
    test_save_promotes_tmp_before_risking_it_on_a_failed_write();
    test_tmp_short_read_with_corrupt_bin_still_quarantines_bin();
    test_tmp_short_read_with_missing_bin_quarantines_tmp();
    test_every_field_survives_save_and_load();
    test_empty_store_survives_save_and_load();
    test_full_store_survives_save_and_load();
    test_loaded_name_is_always_terminated();
    test_loaded_goal_days_are_clamped_into_range();
    test_load_resets_a_dirty_store();
    test_load_ignores_a_zero_sized_notice_buffer();
    test_rescued_tmp_leaves_no_stale_data_past_its_habits();
    test_notice_names_a_kept_backup();
    test_notice_says_every_backup_slot_is_full();
    test_notice_says_the_backup_could_not_be_made();
    test_save_ignores_a_garbage_tmp_next_to_a_good_bin();
    test_save_blocks_when_promoting_tmp_fails();
    test_save_blocks_when_tmp_is_garbage_and_bin_is_missing();
    test_add_refuses_a_thirteenth_habit();
    test_replace_at_persists_only_a_valid_index();
    test_delete_at_closes_the_gap_and_persists();
    test_delete_at_rejects_an_index_past_the_end();
    puts("test_habit_store: ok");
    return 0;
}
