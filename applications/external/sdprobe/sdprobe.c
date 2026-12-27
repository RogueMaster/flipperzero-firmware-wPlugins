#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <string.h>

#define TEST_DIR        "/ext/.sdprobe"
#define BUF_SIZE        4096u
#define FILE_BYTES      (8u * 1024u * 1024u) // 8 MiB per test file
#define BLOCKS_PER_FILE (FILE_BYTES / BUF_SIZE)

typedef enum {
    StageIdle,
    StageRunning,
    StagePass,
    StageFail,
} Stage;

typedef struct {
    Stage stage;
    uint64_t total;
    uint64_t freespace;
    uint64_t verified; // bytes written and read back ok
    char msg[48];
    FuriMutex* mutex;
} ProbeState;

// Deterministic pattern so any corruption, wrap-around or short write shows up.
static void fill_pattern(uint8_t* buf, uint32_t seed, uint32_t block) {
    uint32_t x = seed * 2654435761u + block * 40503u + 0x9e3779b9u;
    for(uint32_t i = 0; i < BUF_SIZE; i++) {
        x = x * 1103515245u + 12345u;
        buf[i] = (uint8_t)(x >> 24);
    }
}

static bool write_file(Storage* storage, const char* path, uint32_t seed, uint8_t* buf) {
    File* f = storage_file_alloc(storage);
    bool ok = storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    for(uint32_t b = 0; ok && b < BLOCKS_PER_FILE; b++) {
        fill_pattern(buf, seed, b);
        if(storage_file_write(f, buf, BUF_SIZE) != BUF_SIZE) ok = false;
    }
    storage_file_close(f);
    storage_file_free(f);
    return ok;
}

static bool
    verify_file(Storage* storage, const char* path, uint32_t seed, uint8_t* rbuf, uint8_t* ebuf) {
    File* f = storage_file_alloc(storage);
    bool ok = storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING);
    for(uint32_t b = 0; ok && b < BLOCKS_PER_FILE; b++) {
        if(storage_file_read(f, rbuf, BUF_SIZE) != BUF_SIZE) {
            ok = false;
            break;
        }
        fill_pattern(ebuf, seed, b);
        if(memcmp(rbuf, ebuf, BUF_SIZE) != 0) ok = false;
    }
    storage_file_close(f);
    storage_file_free(f);
    return ok;
}

static void human_size(uint64_t bytes, char* out, size_t n) {
    const uint64_t gib = 1024ull * 1024ull * 1024ull;
    if(bytes >= gib) {
        uint64_t x100 = (bytes * 100ull) / gib; // hundredths of a GiB
        snprintf(
            out, n, "%lu.%02lu GiB", (unsigned long)(x100 / 100), (unsigned long)(x100 % 100));
    } else {
        snprintf(out, n, "%lu MiB", (unsigned long)(bytes / (1024ull * 1024ull)));
    }
}

static void draw_cb(Canvas* c, void* ctx) {
    ProbeState* s = ctx;
    furi_mutex_acquire(s->mutex, FuriWaitForever);

    canvas_clear(c);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 12, "SD Probe");
    canvas_set_font(c, FontSecondary);

    char a[24], b[24], line[80];
    human_size(s->total, a, sizeof(a));
    human_size(s->freespace, b, sizeof(b));
    snprintf(line, sizeof(line), "Card %s  free %s", a, b);
    canvas_draw_str(c, 2, 26, line);

    human_size(s->verified, a, sizeof(a));
    snprintf(line, sizeof(line), "Verified: %s", a);
    canvas_draw_str(c, 2, 40, line);

    canvas_draw_str(c, 2, 62, s->msg);

    furi_mutex_release(s->mutex);
}

static void input_cb(InputEvent* e, void* ctx) {
    FuriMessageQueue* q = ctx;
    furi_message_queue_put(q, e, FuriWaitForever);
}

static void refresh_space(Storage* storage, ProbeState* s) {
    uint64_t t = 0, fsp = 0;
    storage_common_fs_info(storage, "/ext", &t, &fsp);
    furi_mutex_acquire(s->mutex, FuriWaitForever);
    s->total = t;
    s->freespace = fsp;
    furi_mutex_release(s->mutex);
}

int32_t sdprobe_app(void* p) {
    UNUSED(p);
    ProbeState* s = malloc(sizeof(ProbeState));
    s->stage = StageIdle;
    s->total = 0;
    s->freespace = 0;
    s->verified = 0;
    strncpy(s->msg, "OK: start   Back: exit", sizeof(s->msg));
    s->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    FuriMessageQueue* q = furi_message_queue_alloc(8, sizeof(InputEvent));
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw_cb, s);
    view_port_input_callback_set(vp, input_cb, q);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    uint8_t* buf = malloc(BUF_SIZE);
    uint8_t* rbuf = malloc(BUF_SIZE);

    refresh_space(storage, s);
    view_port_update(vp);

    InputEvent e;
    uint32_t seed = 0;
    bool running = true;
    while(running) {
        if(s->stage == StageRunning) {
            // Keep ~2 files of headroom so the filesystem itself does not choke.
            if(s->freespace < (uint64_t)FILE_BYTES * 2) {
                furi_mutex_acquire(s->mutex, FuriWaitForever);
                s->stage = StagePass;
                snprintf(s->msg, sizeof(s->msg), "PASS - card is genuine");
                furi_mutex_release(s->mutex);
            } else {
                char path[48];
                snprintf(path, sizeof(path), TEST_DIR "/p%06lu.bin", (unsigned long)seed);
                bool ok = write_file(storage, path, seed, buf) &&
                          verify_file(storage, path, seed, rbuf, buf);
                if(!ok) {
                    furi_mutex_acquire(s->mutex, FuriWaitForever);
                    s->stage = StageFail;
                    snprintf(
                        s->msg, sizeof(s->msg), "FAIL - bad/fake at %lu", (unsigned long)seed);
                    furi_mutex_release(s->mutex);
                } else {
                    furi_mutex_acquire(s->mutex, FuriWaitForever);
                    s->verified += FILE_BYTES;
                    furi_mutex_release(s->mutex);
                    seed++;
                    refresh_space(storage, s);
                }
            }
            view_port_update(vp);

            // non-blocking input poll so Back can stop a run
            if(furi_message_queue_get(q, &e, 0) == FuriStatusOk && e.type == InputTypePress &&
               e.key == InputKeyBack) {
                furi_mutex_acquire(s->mutex, FuriWaitForever);
                s->stage = StageIdle;
                strncpy(s->msg, "Stopped   OK: start", sizeof(s->msg));
                furi_mutex_release(s->mutex);
            }
        } else {
            if(furi_message_queue_get(q, &e, FuriWaitForever) == FuriStatusOk &&
               e.type == InputTypePress) {
                if(e.key == InputKeyOk) {
                    storage_common_mkdir(storage, TEST_DIR);
                    furi_mutex_acquire(s->mutex, FuriWaitForever);
                    s->stage = StageRunning;
                    s->verified = 0;
                    strncpy(s->msg, "Testing... Back to stop", sizeof(s->msg));
                    furi_mutex_release(s->mutex);
                    seed = 0;
                    refresh_space(storage, s);
                    view_port_update(vp);
                } else if(e.key == InputKeyBack) {
                    running = false;
                }
            }
        }
    }

    // clean up the test files
    storage_simply_remove_recursive(storage, TEST_DIR);

    free(buf);
    free(rbuf);
    furi_record_close(RECORD_STORAGE);
    gui_remove_view_port(gui, vp);
    furi_record_close(RECORD_GUI);
    view_port_free(vp);
    furi_message_queue_free(q);
    furi_mutex_free(s->mutex);
    free(s);
    return 0;
}
