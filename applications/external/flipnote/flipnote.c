/**
 * FlipNote v1.1 - Virtual Buffer Edition
 *
 * The real file is only written on Save. Until then every change lives in RAM
 * or in a work file (WORK0 / WORK1), so leaving without saving loses nothing but the edits.
 */
#include <furi.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/text_input.h>
#include <gui/modules/number_input.h>
#include <input/input.h>
#include <storage/storage.h>
#include <dialogs/dialogs.h>
#include <lib/toolbox/path.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "font_tiny.h"

/* ---- constants ---- */
#define INDEX_SIZE      512 /* sparse line index: one offset per `stride` lines */
#define BUFFER_LINES    80 /* lines that fit in RAM */
#define LOAD_LINES      60 /* lines loaded at once, the rest is room for new ones */
#define EDGE_LINES      8 /* reload when the cursor gets this close to the buffer edge */
#define MAX_LINE        128
#define CHUNK           256
#define HEADER_H        9
#define SEP_Y           9
#define CONTENT_Y       10
#define SCALE_COUNT     8
#define DEFAULT_SCALE   3 /* 1.00x */
#define HSCROLL_STEP    6
#define HSCROLL_MAX     (MAX_LINE * 8)
#define MENU_TAB_COUNT  3
#define MENU_FILE_COUNT 4
#define MENU_EDIT_COUNT 7
#define MENU_VIEW_COUNT 4
#define WORK0           "/ext/.flipnote.w0"
#define WORK1           "/ext/.flipnote.w1"

/* ---- enums ---- */
typedef enum {
    AppViewEditor = 0,
    AppViewText = 1,
    AppViewNum = 2
} AppViewId;
typedef enum {
    EvPickFolder = 0,
    EvLeave, /* do app->after, asking about unsaved changes first */
    EvSave, /* save to app->savepath */
    EvMessage
} CustomEv;
typedef enum {
    PNone = 0,
    PEditLine,
    PSavePath,
    PFindQ,
    PFindRepQ,
    PFindRepR,
    PGotoRow
} Pending;
typedef enum {
    AfterNothing = 0,
    AfterNew,
    AfterOpen,
    AfterExit
} After;
typedef enum {
    ModeNormal = 0,
    ModeMenu = 1
} EdMode;

/* ---- static data ---- */
typedef struct {
    float zoom;
    uint8_t font; /* 0 = tiny, 1 = secondary, 2 = primary */
    uint8_t pitch; /* row height */
    uint8_t base; /* baseline inside the row */
} Scale;
static const Scale SCALES[SCALE_COUNT] = {
    {0.25f, 0, 7, 6},
    {0.50f, 0, 9, 7},
    {0.75f, 1, 10, 8},
    {1.00f, 1, 13, 10},
    {1.25f, 2, 16, 12},
    {1.50f, 2, 19, 14},
    {1.75f, 2, 22, 15},
    {2.00f, 2, 26, 17},
};
static const char* TAB_NAMES[3] = {"F", "E", "V"};
static const char* FILE_ITEMS[4] = {"New", "Open", "Save", "Save As"};
static const char* EDIT_ITEMS[7] =
    {"Find", "Find+Replace", "Copy Line", "Paste Line", "Delete Row", "Clear All", "Goto Row"};
static const char* VIEW_ITEMS[4] = {"Scale", "Row Numbers", "First Row", "Last Row"};

/* ---- model (heap-allocated via view) ---- */
typedef struct {
    char text[MAX_LINE]; /* what is shown and edited (first 127 chars of long lines) */
    uint32_t off; /* where the line is in src */
    uint32_t len; /* its full size there, line ending included */
    uint32_t tail; /* chars that did not fit in text[], kept as is on save */
    uint8_t eol; /* size of the line ending: 0, 1 or 2 */
    bool edited; /* false: copy the original bytes on save */
} Line;

typedef struct {
    /* file */
    char filename[256];
    char src[256]; /* file that holds the current text, "" = nothing on SD yet */
    bool is_new;
    bool dirty; /* something is not saved to filename */
    bool buf_dirty; /* something in the buffer is not in src */
    bool crlf;
    int total; /* lines in the whole text */
    uint32_t index[INDEX_SIZE]; /* offset of every stride-th line of src */
    int stride;
    /* active buffer */
    Line buf[BUFFER_LINES];
    int buf_start;
    int buf_count;
    uint32_t before; /* src bytes [0, before) go before the buffer */
    uint32_t after; /* src bytes [after, end) go after the buffer */
    uint32_t src_size;
    /* cursor */
    int cursor;
    int scroll;
    /* ui */
    EdMode mode;
    int mtab, mitem;
    bool scale_ed;
    bool row_nums;
    int scale;
    int hscroll; /* horizontal scroll in pixels */
    /* find */
    char fq[MAX_LINE]; /* find query */
    bool fmode;
    int fc; /* current matching line */
    int fidx;
    int ftotal;
} Model;

/* ---- app context ---- */
typedef struct {
    ViewDispatcher* vd;
    View* ev;
    TextInput* ti;
    NumberInput* ni;
    Pending pending;
    After after;
    char ebuf[MAX_LINE]; /* edit buffer for text input */
    char ptxt[MAX_LINE]; /* pending text (find query temp) */
    char savename[MAX_LINE]; /* filename part for save-as folder flow */
    char savepath[256];
    char clipboard[MAX_LINE];
    bool clip_ok;
    char msg[64];
} App;

/* ================================================================
   HELPERS
   ================================================================ */
static void copy_str(char* dst, const char* s, size_t size) {
    size_t n = strlen(s);
    if(n > size - 1) n = size - 1;
    memmove(dst, s, n);
    dst[n] = '\0';
}
static void set_font(Canvas* canvas, int si) {
    if(SCALES[si].font == 0)
        canvas_set_custom_u8g2_font(canvas, font_tiny);
    else
        canvas_set_font(canvas, SCALES[si].font == 2 ? FontPrimary : FontSecondary);
}
static int vis(int si) {
    return (64 - CONTENT_Y) / SCALES[si].pitch;
}
static int mitems(int t) {
    if(t == 0) return MENU_FILE_COUNT;
    if(t == 1) return MENU_EDIT_COUNT;
    return MENU_VIEW_COUNT;
}
static const char* mname(int t, int i) {
    if(t == 0) return FILE_ITEMS[i];
    if(t == 1) return EDIT_ITEMS[i];
    return VIEW_ITEMS[i];
}
static void fix_scroll(Model* m) {
    int v = vis(m->scale);
    if(m->cursor >= m->total) m->cursor = m->total - 1;
    if(m->cursor < 0) m->cursor = 0;
    if(m->cursor < m->scroll) m->scroll = m->cursor;
    if(m->cursor >= m->scroll + v) m->scroll = m->cursor - v + 1;
    if(m->scroll < 0) m->scroll = 0;
}
static Line* line_at(Model* m, int idx) {
    int rel = idx - m->buf_start;
    return (rel >= 0 && rel < m->buf_count) ? &m->buf[rel] : NULL;
}

/* ================================================================
   BUFFERED FILE READER
   ================================================================ */
typedef struct {
    File* f;
    uint8_t data[CHUNK];
    size_t n, i;
    uint32_t pos; /* offset of the next byte */
} Reader;

static void rd_seek(Reader* r, uint32_t pos) {
    storage_file_seek(r->f, pos, true);
    r->pos = pos;
    r->n = r->i = 0;
}
static int rd_byte(Reader* r) {
    if(r->i >= r->n) {
        r->n = storage_file_read(r->f, r->data, CHUNK);
        r->i = 0;
        if(!r->n) return -1;
    }
    r->pos++;
    return r->data[r->i++];
}

/* ================================================================
   FILE INDEXING
   ================================================================ */
static void index_add(Model* m, int line, uint32_t off) {
    if(line % m->stride) return;
    if(line / m->stride >= INDEX_SIZE) {
        /* index is full: keep every second entry */
        for(int i = 0; i < INDEX_SIZE / 2; i++)
            m->index[i] = m->index[i * 2];
        m->stride *= 2;
        if(line % m->stride) return;
    }
    m->index[line / m->stride] = off;
}

static bool index_src(Model* m) {
    m->stride = 1;
    m->index[0] = 0;
    m->total = 1;
    m->src_size = 0;
    if(!m->src[0]) return true;

    Storage* s = furi_record_open(RECORD_STORAGE);
    Reader r = {.f = storage_file_alloc(s)};
    bool ok = storage_file_open(r.f, m->src, FSAM_READ, FSOM_OPEN_EXISTING);
    if(ok) {
        int lines = 0, c, prev = 0;
        uint32_t line_off = 0;
        while((c = rd_byte(&r)) >= 0) {
            if(c == '\n') {
                if(lines == 0) m->crlf = (prev == '\r');
                lines++;
                line_off = r.pos;
                index_add(m, lines, line_off);
            }
            prev = c;
        }
        m->src_size = r.pos;
        /* the last line may have no line ending */
        if(line_off < r.pos) lines++;
        m->total = lines ? lines : 1;
    }
    storage_file_free(r.f);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

/* ================================================================
   BUFFER LOADING
   ================================================================ */
static void read_line(Reader* r, Line* l) {
    memset(l, 0, sizeof(Line));
    l->off = r->pos;
    int pos = 0, c, prev = 0;
    uint32_t chars = 0;
    while((c = rd_byte(r)) >= 0) {
        if(c == '\n') {
            l->eol = 1;
            if(prev == '\r') {
                l->eol = 2;
                chars--;
                if(pos > (int)chars) pos--;
            }
            break;
        }
        if(pos < MAX_LINE - 1) l->text[pos++] = (char)c;
        chars++;
        prev = c;
    }
    l->text[pos] = '\0';
    l->tail = chars - pos;
    l->len = r->pos - l->off;
}

static void load_buf(Model* m, int start) {
    if(start > m->total - LOAD_LINES) start = m->total - LOAD_LINES;
    if(start < 0) start = 0;
    m->buf_start = start;
    m->buf_count = 0;
    m->buf_dirty = false;
    m->before = m->after = 0;

    if(m->src[0]) {
        Storage* s = furi_record_open(RECORD_STORAGE);
        Reader r = {.f = storage_file_alloc(s)};
        if(storage_file_open(r.f, m->src, FSAM_READ, FSOM_OPEN_EXISTING)) {
            rd_seek(&r, m->index[start / m->stride]);
            for(int skip = start % m->stride; skip > 0;) {
                int c = rd_byte(&r);
                if(c < 0) break;
                if(c == '\n') skip--;
            }
            m->before = r.pos;
            while(m->buf_count < LOAD_LINES && start + m->buf_count < m->total)
                read_line(&r, &m->buf[m->buf_count++]);
            m->after = r.pos;
        }
        storage_file_free(r.f);
        furi_record_close(RECORD_STORAGE);
    }
    if(m->buf_count == 0) {
        memset(&m->buf[0], 0, sizeof(Line));
        m->buf_count = 1;
    }
}

/* ================================================================
   WRITING
   ================================================================ */
static bool put(File* f, const void* data, size_t n) {
    return n == 0 || storage_file_write(f, data, n) == n;
}
static bool copy_range(File* rf, File* wf, uint32_t off, uint32_t len) {
    uint8_t chunk[CHUNK];
    if(len == 0) return true;
    if(!storage_file_seek(rf, off, true)) return false;
    while(len > 0) {
        size_t n = len > CHUNK ? CHUNK : len;
        if(storage_file_read(rf, chunk, n) != n) return false;
        if(!put(wf, chunk, n)) return false;
        len -= n;
    }
    return true;
}
static bool write_all(Model* m, File* rf, File* wf) {
    const char* eol = m->crlf ? "\r\n" : "\n";
    if(!copy_range(rf, wf, 0, m->before)) return false;
    for(int i = 0; i < m->buf_count; i++) {
        Line* l = &m->buf[i];
        bool last = (i == m->buf_count - 1) && m->after >= m->src_size;
        if(!l->edited) {
            if(!copy_range(rf, wf, l->off, l->len)) return false;
            if(l->eol || last) continue;
        } else {
            if(!put(wf, l->text, strlen(l->text))) return false;
            if(!copy_range(rf, wf, l->off + l->len - l->eol - l->tail, l->tail)) return false;
            /* an empty text is an empty file, not one empty line */
            if(last && m->total == 1 && !l->text[0]) continue;
        }
        if(!put(wf, eol, strlen(eol))) return false;
    }
    return copy_range(rf, wf, m->after, m->src_size - m->after);
}

static const char* spare_work(Model* m) {
    return strcmp(m->src, WORK0) == 0 ? WORK1 : WORK0;
}
/* src moves to a freshly written work file, the old work file goes away */
static void switch_src(Model* m, Storage* s, const char* path) {
    if(strcmp(m->src, WORK0) == 0 || strcmp(m->src, WORK1) == 0) storage_simply_remove(s, m->src);
    copy_str(m->src, path, sizeof(m->src));
}

/* Write the whole text to a work file. If it fails (SD full), nothing changes. */
static bool flush(Model* m) {
    Storage* s = furi_record_open(RECORD_STORAGE);
    File* rf = storage_file_alloc(s);
    File* wf = storage_file_alloc(s);
    const char* work = spare_work(m);
    bool ok = !m->src[0] || storage_file_open(rf, m->src, FSAM_READ, FSOM_OPEN_EXISTING);
    ok = ok && storage_file_open(wf, work, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    ok = ok && write_all(m, rf, wf) && storage_file_sync(wf);
    storage_file_close(rf);
    if(!storage_file_close(wf)) ok = false;
    storage_file_free(rf);
    storage_file_free(wf);
    if(ok) {
        switch_src(m, s, work);
        index_src(m);
        load_buf(m, m->cursor - LOAD_LINES / 2);
    } else {
        storage_simply_remove(s, work);
    }
    furi_record_close(RECORD_STORAGE);
    return ok;
}

/* Keep the cursor line (and some lines around it) in the buffer */
static bool ensure_loaded(Model* m) {
    int end = m->buf_start + m->buf_count;
    bool low = m->cursor < m->buf_start + EDGE_LINES && m->buf_start > 0;
    bool high = m->cursor >= end - EDGE_LINES && end < m->total;
    if(low || high) {
        if(!m->buf_dirty) {
            load_buf(m, m->cursor - LOAD_LINES / 2);
        } else if(!flush(m)) {
            /* could not write: stay inside the lines we still have */
            if(m->cursor < m->buf_start) m->cursor = m->buf_start;
            if(m->cursor >= end) m->cursor = end - 1;
            fix_scroll(m);
            return false;
        }
    }
    fix_scroll(m);
    return true;
}

static void clear_text(Model* m) {
    memset(&m->buf[0], 0, sizeof(Line));
    m->buf[0].edited = true;
    m->buf_count = 1;
    m->buf_start = 0;
    m->before = m->after = m->src_size = 0;
    m->total = 1;
    m->cursor = m->scroll = m->hscroll = 0;
}
static void drop_work(Model* m) {
    Storage* s = furi_record_open(RECORD_STORAGE);
    storage_simply_remove(s, WORK0);
    storage_simply_remove(s, WORK1);
    furi_record_close(RECORD_STORAGE);
    m->src[0] = '\0';
}
static void new_file(Model* m) {
    drop_work(m);
    clear_text(m);
    m->is_new = true;
    m->dirty = m->buf_dirty = m->crlf = false;
    copy_str(m->filename, "(new)", sizeof(m->filename));
}
static bool open_file(Model* m, const char* path) {
    new_file(m);
    copy_str(m->src, path, sizeof(m->src));
    if(!index_src(m)) {
        new_file(m);
        return false;
    }
    copy_str(m->filename, path, sizeof(m->filename));
    m->is_new = false;
    load_buf(m, 0);
    return true;
}

/* The text is fully written next to the target first, then takes its place */
static bool save_file(Model* m, const char* dst) {
    if(!flush(m)) return false;
    Storage* s = furi_record_open(RECORD_STORAGE);
    storage_simply_remove(s, dst);
    bool ok = storage_common_rename(s, m->src, dst) == FSE_OK;
    furi_record_close(RECORD_STORAGE);
    if(ok) {
        copy_str(m->src, dst, sizeof(m->src));
        copy_str(m->filename, dst, sizeof(m->filename));
        m->is_new = false;
        m->dirty = false;
    }
    ensure_loaded(m);
    return ok;
}

/* ================================================================
   INSERT / DELETE LINES (within buffer)
   ================================================================ */
static bool insert_below(Model* m, const char* text) {
    if(m->buf_count >= BUFFER_LINES && !flush(m)) return false;
    int rel = m->cursor - m->buf_start;
    if(rel < 0 || rel >= m->buf_count) return true;
    memmove(&m->buf[rel + 2], &m->buf[rel + 1], sizeof(Line) * (m->buf_count - rel - 1));
    Line* l = &m->buf[rel + 1];
    memset(l, 0, sizeof(Line));
    copy_str(l->text, text, MAX_LINE);
    l->edited = true;
    m->buf_count++;
    m->total++;
    m->cursor++;
    m->dirty = m->buf_dirty = true;
    return ensure_loaded(m);
}

static bool delete_line(Model* m) {
    int rel = m->cursor - m->buf_start;
    if(rel < 0 || rel >= m->buf_count) return true;
    m->dirty = m->buf_dirty = true;
    if(m->total <= 1) {
        memset(&m->buf[rel], 0, sizeof(Line));
        m->buf[rel].edited = true;
        return true;
    }
    memmove(&m->buf[rel], &m->buf[rel + 1], sizeof(Line) * (m->buf_count - rel - 1));
    m->buf_count--;
    m->total--;
    fix_scroll(m);
    return ensure_loaded(m);
}

/* ================================================================
   FIND / REPLACE (streams through the whole file, any line length)
   ================================================================ */
static void kmp_build(const char* q, int n, uint8_t* fail) {
    fail[0] = 0;
    for(int i = 1, k = 0; i < n; i++) {
        while(k > 0 && q[i] != q[k])
            k = fail[k - 1];
        if(q[i] == q[k]) k++;
        fail[i] = (uint8_t)k;
    }
}

/* Go to the next (dir=1) or previous (dir=-1) matching line, dir=0 accepts line `from` too */
static bool find_go(Model* m, int from, int dir) {
    m->ftotal = 0;
    m->fidx = 0;
    m->fc = -1;
    int n = (int)strlen(m->fq);
    if(!n) return true;
    if((m->buf_dirty || !m->src[0]) && !flush(m)) return false;

    uint8_t fail[MAX_LINE];
    kmp_build(m->fq, n, fail);
    int first = -1, last = -1, next = -1, prev = -1, next_i = 0, prev_i = 0;
    Storage* s = furi_record_open(RECORD_STORAGE);
    Reader r = {.f = storage_file_alloc(s)};
    if(storage_file_open(r.f, m->src, FSAM_READ, FSOM_OPEN_EXISTING)) {
        int line = 0, k = 0, c;
        bool hit = false;
        while((c = rd_byte(&r)) >= 0) {
            if(c == '\n') {
                line++;
                k = 0;
                hit = false;
                continue;
            }
            if(hit) continue;
            while(k > 0 && (char)c != m->fq[k])
                k = fail[k - 1];
            if((char)c == m->fq[k]) k++;
            if(k < n) continue;
            hit = true;
            k = 0;
            if(first < 0) first = line;
            last = line;
            if(line < from) {
                prev = line;
                prev_i = m->ftotal;
            }
            if(next < 0 && (line > from || (dir == 0 && line == from))) {
                next = line;
                next_i = m->ftotal;
            }
            m->ftotal++;
        }
    }
    storage_file_free(r.f);
    furi_record_close(RECORD_STORAGE);
    if(!m->ftotal) return true;

    if(dir >= 0) {
        m->fc = next >= 0 ? next : first;
        m->fidx = next >= 0 ? next_i : 0;
    } else {
        m->fc = prev >= 0 ? prev : last;
        m->fidx = prev >= 0 ? prev_i : m->ftotal - 1;
    }
    m->cursor = m->fc;
    return ensure_loaded(m);
}

/* Returns number of replacements, -1 on write error */
static int replace_all(Model* m, const char* q, const char* rep) {
    int n = (int)strlen(q), count = 0;
    if(!n) return 0;
    if((m->buf_dirty || !m->src[0]) && !flush(m)) return -1;

    uint8_t fail[MAX_LINE];
    kmp_build(q, n, fail);
    size_t rlen = strlen(rep);
    const char* work = spare_work(m);
    Storage* s = furi_record_open(RECORD_STORAGE);
    Reader r = {.f = storage_file_alloc(s)};
    File* wf = storage_file_alloc(s);
    bool ok = storage_file_open(r.f, m->src, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_open(wf, work, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    uint8_t out[CHUNK];
    size_t on = 0;
    int k = 0, c;
    while(ok && (c = rd_byte(&r)) >= 0) {
        /* room for the longest thing one step can add */
        if(on + MAX_LINE > CHUNK) {
            ok = put(wf, out, on);
            on = 0;
        }
        while(k > 0 && (char)c != q[k]) {
            int f = fail[k - 1];
            memcpy(out + on, q, k - f);
            on += k - f;
            k = f;
        }
        if((char)c == q[k])
            k++;
        else
            out[on++] = (uint8_t)c;
        if(k == n) {
            memcpy(out + on, rep, rlen);
            on += rlen;
            k = 0;
            count++;
        }
    }
    ok = ok && put(wf, out, on) && put(wf, q, k) && storage_file_sync(wf);
    storage_file_close(r.f);
    if(!storage_file_close(wf)) ok = false;
    storage_file_free(r.f);
    storage_file_free(wf);
    if(ok && count > 0) {
        switch_src(m, s, work);
        index_src(m);
        fix_scroll(m);
        load_buf(m, m->cursor - LOAD_LINES / 2);
        m->dirty = true;
    } else {
        storage_simply_remove(s, work);
    }
    furi_record_close(RECORD_STORAGE);
    return ok ? count : -1;
}

/* ================================================================
   DRAW
   ================================================================ */
static void draw_header(Canvas* canvas, Model* m) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 0, 0, 128, CONTENT_Y);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    char info[24];
    if(m->fmode) {
        char hdr[MAX_LINE + 4];
        snprintf(hdr, sizeof(hdr), "/%s", m->fq);
        canvas_draw_str(canvas, 1, 7, hdr);
        if(m->ftotal > 0)
            snprintf(info, sizeof(info), "%d/%d", m->fidx + 1, m->ftotal);
        else
            snprintf(info, sizeof(info), "no match");
    } else {
        const int tx[3] = {1, 14, 27};
        for(int t = 0; t < MENU_TAB_COUNT; t++) {
            bool act = (m->mode == ModeMenu && m->mtab == t);
            if(act) {
                canvas_draw_box(canvas, tx[t], 0, 11, HEADER_H);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str(canvas, tx[t] + 2, 7, TAB_NAMES[t]);
            canvas_set_color(canvas, ColorBlack);
        }
        canvas_draw_line(canvas, 40, 0, 40, HEADER_H - 1);
        const char* fn = strrchr(m->filename, '/');
        fn = fn ? fn + 1 : m->filename;
        char disp[48];
        snprintf(
            disp, sizeof(disp), "%s%s%.26s", m->hscroll > 0 ? "<" : "", m->dirty ? "*" : "", fn);
        canvas_draw_str(canvas, 42, 7, disp);
        snprintf(info, sizeof(info), "%dL", m->total);
    }
    /* right part, on top of a long name or query */
    int w = canvas_string_width(canvas, info);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 125 - w, 0, w + 3, HEADER_H);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str(canvas, 127 - w, 7, info);
    canvas_draw_line(canvas, 0, SEP_Y, 127, SEP_Y);
}

static void draw_cb(Canvas* canvas, void* ctx) {
    Model* m = (Model*)ctx;
    canvas_clear(canvas);

    /* content */
    const Scale* sc = &SCALES[m->scale];
    int vv = vis(m->scale);
    char rn[12];
    set_font(canvas, m->scale);
    int cx = 2;
    if(m->row_nums) {
        /* gutter fits the longest number on screen */
        int lastn = m->scroll + vv;
        if(lastn > m->total) lastn = m->total;
        snprintf(rn, sizeof(rn), "%d", lastn);
        cx = canvas_string_width(canvas, rn) + 5;
    }
    for(int i = 0; i < vv; i++) {
        int idx = m->scroll + i;
        if(idx >= m->total) break;
        int ty = CONTENT_Y + i * sc->pitch, by = ty + sc->base;
        Color bg = ColorWhite, fg = ColorBlack;
        if(idx == m->cursor) {
            bg = ColorBlack;
            fg = ColorWhite;
        }
        canvas_set_color(canvas, bg);
        canvas_draw_box(canvas, 0, ty, 128, sc->pitch);
        canvas_set_color(canvas, fg);
        Line* l = line_at(m, idx);
        if(l) canvas_draw_str(canvas, cx - m->hscroll, by, l->text);
        /* hide the part that scrolled under the row numbers */
        canvas_set_color(canvas, bg);
        canvas_draw_box(canvas, 0, ty, cx - 1, sc->pitch);
        canvas_set_color(canvas, fg);
        if(m->row_nums) {
            snprintf(rn, sizeof(rn), "%d", idx + 1);
            canvas_draw_str(canvas, 1, by, rn);
        }
    }
    canvas_set_color(canvas, ColorBlack);
    draw_header(canvas, m);

    /* menu dropdown */
    if(m->mode == ModeMenu) {
        int tab = m->mtab, ic = mitems(tab);
        int ih = 9, mw = 78;
        int max_vis = (63 - HEADER_H - 1 - 3) / ih;
        int scroll_off = (m->mitem >= max_vis) ? (m->mitem - max_vis + 1) : 0;
        int drawn = ic - scroll_off;
        if(drawn > max_vis) drawn = max_vis;
        int mh = drawn * ih + 3;
        const int tabx[3] = {1, 14, 27};
        int mx = tabx[tab];
        if(mx + mw > 127) mx = 127 - mw;
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rbox(canvas, mx, HEADER_H + 1, mw, mh, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rframe(canvas, mx, HEADER_H + 1, mw, mh, 2);
        canvas_set_font(canvas, FontSecondary);
        for(int i = 0; i < drawn; i++) {
            int item = i + scroll_off;
            int iy = HEADER_H + 2 + i * ih;
            bool sel = (item == m->mitem);
            if(sel) {
                canvas_set_color(canvas, ColorWhite);
                canvas_draw_box(canvas, mx + 1, iy, mw - 2, ih);
                canvas_set_color(canvas, ColorBlack);
            } else
                canvas_set_color(canvas, ColorWhite);
            char lbl[40];
            if(tab == 2 && item == 0) {
                if(m->scale_ed)
                    snprintf(lbl, sizeof(lbl), "<%.2f>", (double)SCALES[m->scale].zoom);
                else
                    snprintf(lbl, sizeof(lbl), "Scale %.2f", (double)SCALES[m->scale].zoom);
            } else if(tab == 2 && item == 1) {
                snprintf(lbl, sizeof(lbl), "Row# [%s]", m->row_nums ? "ON" : "OFF");
            } else {
                snprintf(lbl, sizeof(lbl), "%s", mname(tab, item));
            }
            canvas_draw_str(canvas, mx + 4, iy + ih - 2, lbl);
        }
        /* scroll arrows */
        if(scroll_off > 0) canvas_draw_str(canvas, mx + mw - 8, HEADER_H + 3, "^");
        if(scroll_off + drawn < ic) canvas_draw_str(canvas, mx + mw - 8, HEADER_H + mh - 2, "v");
        canvas_set_color(canvas, ColorBlack);
    }
}

/* ================================================================
   FORWARD DECLS
   ================================================================ */
static void text_done(void* ctx);
static void num_done(void* ctx, int32_t n);

static void show_text(App* app, Pending what, const char* hdr, const char* pre, size_t min_len) {
    app->pending = what;
    copy_str(app->ebuf, pre, MAX_LINE);
    text_input_reset(app->ti);
    text_input_set_header_text(app->ti, hdr);
#if defined(MOMENTUM_FW) || defined(FW_ORIGIN_Momentum)
    text_input_show_illegal_symbols(app->ti, true);
#endif
    text_input_set_minimum_length(app->ti, min_len);
    text_input_set_result_callback(app->ti, text_done, app, app->ebuf, MAX_LINE, false);
    view_dispatcher_switch_to_view(app->vd, AppViewText);
}
static void show_msg(App* app, const char* msg) {
    copy_str(app->msg, msg, sizeof(app->msg));
    view_dispatcher_send_custom_event(app->vd, EvMessage);
}
static void show_sd_error(App* app) {
    show_msg(app, "Can't write to SD card.\nIs it full?");
}

/* ================================================================
   CUSTOM EVENTS (blocking dialogs on main thread)
   The model must not be held while a dialog is open.
   ================================================================ */
static DialogMessageButton
    ask(const char* header,
        const char* text,
        const char* left,
        const char* mid,
        const char* right) {
    DialogsApp* d = furi_record_open(RECORD_DIALOGS);
    DialogMessage* msg = dialog_message_alloc();
    if(header) dialog_message_set_header(msg, header, 64, 4, AlignCenter, AlignTop);
    dialog_message_set_text(msg, text, 64, 30, AlignCenter, AlignCenter);
    dialog_message_set_buttons(msg, left, mid, right);
    DialogMessageButton b = dialog_message_show(d, msg);
    dialog_message_free(msg);
    furi_record_close(RECORD_DIALOGS);
    return b;
}
static bool browse(FuriString* p) {
    DialogsApp* d = furi_record_open(RECORD_DIALOGS);
    DialogsFileBrowserOptions opts;
    dialog_file_browser_set_basic_options(&opts, "*", NULL);
    opts.hide_dot_files = true;
    bool ok = dialog_file_browser_show(d, p, p, &opts);
    furi_record_close(RECORD_DIALOGS);
    return ok;
}

static void do_after(App* app) {
    After what = app->after;
    app->after = AfterNothing;
    if(what == AfterExit) {
        view_dispatcher_stop(app->vd);
    } else if(what == AfterNew) {
        Model* m = (Model*)view_get_model(app->ev);
        new_file(m);
        view_commit_model(app->ev, true);
    } else if(what == AfterOpen) {
        FuriString* p = furi_string_alloc_set_str("/ext");
        if(browse(p)) {
            Model* m = (Model*)view_get_model(app->ev);
            bool ok = open_file(m, furi_string_get_cstr(p));
            view_commit_model(app->ev, true);
            if(!ok) show_msg(app, "Can't open this file");
        }
        furi_string_free(p);
    }
}

static void do_save(App* app) {
    Model* m = (Model*)view_get_model(app->ev);
    bool other = m->is_new || strcmp(app->savepath, m->filename) != 0;
    view_commit_model(app->ev, false);
    if(other) {
        Storage* s = furi_record_open(RECORD_STORAGE);
        bool exists = storage_file_exists(s, app->savepath);
        furi_record_close(RECORD_STORAGE);
        if(exists && ask("File exists", "Replace it?", "Cancel", NULL, "Replace") !=
                         DialogMessageButtonRight) {
            app->after = AfterNothing;
            return;
        }
    }
    m = (Model*)view_get_model(app->ev);
    bool ok = save_file(m, app->savepath);
    view_commit_model(app->ev, true);
    if(ok) {
        do_after(app);
    } else {
        app->after = AfterNothing;
        show_sd_error(app);
    }
}

/* Save under the current name, or ask for one */
static void start_save(App* app) {
    Model* m = (Model*)view_get_model(app->ev);
    bool is_new = m->is_new;
    if(!is_new) copy_str(app->savepath, m->filename, sizeof(app->savepath));
    view_commit_model(app->ev, false);
    if(is_new)
        show_text(app, PSavePath, "Save As", "/ext/", 1);
    else
        view_dispatcher_send_custom_event(app->vd, EvSave);
}

static bool custom_ev(void* ctx, uint32_t ev) {
    App* app = (App*)ctx;
    if(ev == EvMessage) {
        ask(NULL, app->msg, NULL, "OK", NULL);
    } else if(ev == EvSave) {
        do_save(app);
    } else if(ev == EvLeave) {
        Model* m = (Model*)view_get_model(app->ev);
        bool dirty = m->dirty;
        view_commit_model(app->ev, false);
        if(!dirty) {
            do_after(app);
        } else {
            DialogMessageButton b =
                ask("Unsaved changes", "Save before leaving?", "Discard", NULL, "Save");
            if(b == DialogMessageButtonRight)
                start_save(app);
            else if(b == DialogMessageButtonLeft)
                do_after(app);
            else
                app->after = AfterNothing;
        }
    } else if(ev == EvPickFolder) {
        FuriString* p = furi_string_alloc_set_str("/ext");
        if(browse(p)) {
            FuriString* dir = furi_string_alloc();
            path_extract_dirname(furi_string_get_cstr(p), dir);
            snprintf(
                app->savepath,
                sizeof(app->savepath),
                "%s/%s",
                furi_string_get_cstr(dir),
                app->savename);
            furi_string_free(dir);
            do_save(app);
        } else {
            app->after = AfterNothing;
        }
        furi_string_free(p);
    } else {
        return false;
    }
    return true;
}

/* ================================================================
   TEXT INPUT DONE
   ================================================================ */
static void text_done(void* ctx) {
    App* app = ctx;
    Pending act = app->pending;
    app->pending = PNone;
    if(act == PFindRepQ) {
        copy_str(app->ptxt, app->ebuf, MAX_LINE);
        show_text(app, PFindRepR, "Replace with", "", 0);
        return;
    }
    view_dispatcher_switch_to_view(app->vd, AppViewEditor);
    if(act == PSavePath) {
        if(app->ebuf[0] == '/') {
            copy_str(app->savepath, app->ebuf, sizeof(app->savepath));
            view_dispatcher_send_custom_event(app->vd, EvSave);
        } else {
            copy_str(app->savename, app->ebuf, sizeof(app->savename));
            view_dispatcher_send_custom_event(app->vd, EvPickFolder);
        }
        return;
    }

    bool ok = true;
    int replaced = -1;
    Model* m = (Model*)view_get_model(app->ev);
    if(act == PEditLine) {
        Line* l = line_at(m, m->cursor);
        if(l && strcmp(l->text, app->ebuf) != 0) {
            copy_str(l->text, app->ebuf, MAX_LINE);
            l->edited = true;
            m->dirty = m->buf_dirty = true;
            /* long line: reload it, so its hidden end moves into view */
            if(l->tail) ok = flush(m);
        }
    } else if(act == PFindQ) {
        copy_str(m->fq, app->ebuf, MAX_LINE);
        m->fmode = true;
        ok = find_go(m, m->cursor, 0);
    } else if(act == PFindRepR) {
        replaced = replace_all(m, app->ptxt, app->ebuf);
        ok = replaced >= 0;
    }
    view_commit_model(app->ev, true);
    if(!ok) {
        show_sd_error(app);
    } else if(act == PFindRepR) {
        char msg[32];
        snprintf(msg, sizeof(msg), "Replaced: %d", replaced);
        show_msg(app, msg);
    }
}

/* ================================================================
   NUMBER INPUT DONE (goto row)
   ================================================================ */
static void num_done(void* ctx, int32_t n) {
    App* app = ctx;
    Model* m = (Model*)view_get_model(app->ev);
    m->cursor = (int)n - 1;
    fix_scroll(m);
    bool ok = ensure_loaded(m);
    view_commit_model(app->ev, true);
    view_dispatcher_switch_to_view(app->vd, AppViewEditor);
    if(!ok) show_sd_error(app);
}

/* ================================================================
   NAV CALLBACK
   ================================================================ */
static bool nav_cb(void* ctx) {
    App* app = ctx;
    app->pending = PNone;
    app->after = AfterNothing;
    view_dispatcher_switch_to_view(app->vd, AppViewEditor);
    return true;
}

/* ================================================================
   INPUT CALLBACK
   ================================================================ */
typedef enum {
    DoNothing = 0,
    DoLeave,
    DoSave,
    DoSaveAs,
    DoEdit,
    DoFind,
    DoReplace,
    DoGoto
} Do;

static bool input_cb(InputEvent* ev, void* ctx) {
    App* app = ctx;
    if(ev->type != InputTypeShort && ev->type != InputTypeLong && ev->type != InputTypeRepeat)
        return false;
    /* holding OK or Back is one action, not many */
    if(ev->type == InputTypeRepeat && (ev->key == InputKeyOk || ev->key == InputKeyBack))
        return true;

    Model* m = (Model*)view_get_model(app->ev);
    Do act = DoNothing;
    bool ok = true;

    if(m->fmode) {
        /* FIND NAV MODE */
        if(ev->key == InputKeyBack || ev->key == InputKeyOk) {
            m->fmode = false;
            m->fc = -1;
        } else if(ev->key == InputKeyDown) {
            ok = find_go(m, m->cursor, 1);
        } else if(ev->key == InputKeyUp) {
            ok = find_go(m, m->cursor, -1);
        } else if(ev->key == InputKeyLeft) {
            m->hscroll = m->hscroll > HSCROLL_STEP ? m->hscroll - HSCROLL_STEP : 0;
        } else if(ev->key == InputKeyRight) {
            if(m->hscroll < HSCROLL_MAX) m->hscroll += HSCROLL_STEP;
        }
    } else if(m->mode == ModeNormal) {
        /* EDITOR MODE */
        if(ev->key == InputKeyBack) {
            if(ev->type == InputTypeLong) {
                app->after = AfterExit;
                act = DoLeave;
            } else {
                m->mode = ModeMenu;
                m->mtab = 0;
                m->mitem = 0;
            }
        } else if(ev->key == InputKeyUp) {
            if(m->cursor > 0) {
                m->cursor--;
                ok = ensure_loaded(m);
            }
        } else if(ev->key == InputKeyDown) {
            if(m->cursor < m->total - 1) {
                m->cursor++;
                ok = ensure_loaded(m);
            }
        } else if(ev->key == InputKeyLeft) {
            m->hscroll = m->hscroll > HSCROLL_STEP ? m->hscroll - HSCROLL_STEP : 0;
        } else if(ev->key == InputKeyRight) {
            if(m->hscroll < HSCROLL_MAX) m->hscroll += HSCROLL_STEP;
        } else if(ev->key == InputKeyOk) {
            if(ev->type == InputTypeLong)
                act = DoEdit;
            else
                ok = insert_below(m, "");
        }
    } else if(m->scale_ed) {
        /* SCALE PICKER */
        if(ev->key == InputKeyLeft && m->scale > 0)
            m->scale--;
        else if(ev->key == InputKeyRight && m->scale < SCALE_COUNT - 1)
            m->scale++;
        else if(ev->key == InputKeyOk || ev->key == InputKeyBack) {
            m->scale_ed = false;
            m->mode = ModeNormal;
        }
        fix_scroll(m);
    } else {
        /* MENU MODE */
        if(ev->key == InputKeyBack) {
            m->mode = ModeNormal;
        } else if(ev->key == InputKeyLeft) {
            if(m->mtab > 0) {
                m->mtab--;
                m->mitem = 0;
            }
        } else if(ev->key == InputKeyRight) {
            if(m->mtab < MENU_TAB_COUNT - 1) {
                m->mtab++;
                m->mitem = 0;
            }
        } else if(ev->key == InputKeyUp) {
            if(m->mitem > 0) m->mitem--;
        } else if(ev->key == InputKeyDown) {
            if(m->mitem < mitems(m->mtab) - 1) m->mitem++;
        } else if(ev->key == InputKeyOk) {
            int tab = m->mtab, item = m->mitem;
            m->mode = ModeNormal;
            if(tab == 0) {
                if(item == 0) { /* New */
                    app->after = AfterNew;
                    act = DoLeave;
                } else if(item == 1) { /* Open */
                    app->after = AfterOpen;
                    act = DoLeave;
                } else if(item == 2) { /* Save */
                    act = DoSave;
                } else if(item == 3) { /* Save As */
                    act = DoSaveAs;
                }
            } else if(tab == 1) {
                if(item == 0) {
                    act = DoFind;
                } else if(item == 1) {
                    act = DoReplace;
                } else if(item == 2) { /* Copy Line */
                    Line* l = line_at(m, m->cursor);
                    if(l) {
                        copy_str(app->clipboard, l->text, MAX_LINE);
                        app->clip_ok = true;
                    }
                } else if(item == 3) { /* Paste Line */
                    if(app->clip_ok) ok = insert_below(m, app->clipboard);
                } else if(item == 4) { /* Delete Row */
                    ok = delete_line(m);
                } else if(item == 5) { /* Clear All */
                    drop_work(m);
                    clear_text(m);
                    m->dirty = m->buf_dirty = true;
                } else if(item == 6) { /* Goto Row */
                    act = DoGoto;
                }
            } else if(tab == 2) {
                if(item == 0) {
                    m->scale_ed = true;
                    m->mode = ModeMenu;
                } else if(item == 1) {
                    m->row_nums = !m->row_nums;
                } else { /* First Row, Last Row */
                    m->cursor = (item == 2) ? 0 : m->total - 1;
                    m->hscroll = 0;
                    ok = ensure_loaded(m);
                }
            }
        }
    }

    char line[MAX_LINE] = "";
    Line* cur = line_at(m, m->cursor);
    if(act == DoEdit && cur) copy_str(line, cur->text, MAX_LINE);
    int row = m->cursor + 1, total = m->total;
    view_commit_model(app->ev, true);

    /* the model is released here, other views and dialogs are fine */
    if(!ok) show_sd_error(app);
    if(act == DoLeave) {
        view_dispatcher_send_custom_event(app->vd, EvLeave);
    } else if(act == DoSave) {
        start_save(app);
    } else if(act == DoSaveAs) {
        show_text(app, PSavePath, "Save As", "/ext/", 1);
    } else if(act == DoEdit) {
        if(cur) show_text(app, PEditLine, "Edit Line", line, 0);
    } else if(act == DoFind) {
        show_text(app, PFindQ, "Find", "", 1);
    } else if(act == DoReplace) {
        show_text(app, PFindRepQ, "Find", "", 1);
    } else if(act == DoGoto) {
        number_input_set_header_text(app->ni, "Goto Row");
        number_input_set_result_callback(app->ni, num_done, app, row, 1, total);
        view_dispatcher_switch_to_view(app->vd, AppViewNum);
    }
    return true;
}

/* ================================================================
   ENTRY POINT
   ================================================================ */
int32_t flipnote_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    furi_assert(app);
    memset(app, 0, sizeof(App));

    app->vd = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->vd, app);
    view_dispatcher_set_navigation_event_callback(app->vd, nav_cb);
    view_dispatcher_set_custom_event_callback(app->vd, custom_ev);

    app->ev = view_alloc();
    view_set_context(app->ev, app);
    view_set_draw_callback(app->ev, draw_cb);
    view_set_input_callback(app->ev, input_cb);
    view_allocate_model(app->ev, ViewModelTypeLocking, sizeof(Model));

    Model* m = (Model*)view_get_model(app->ev);
    memset(m, 0, sizeof(Model));
    m->scale = DEFAULT_SCALE;
    m->row_nums = true;
    m->fc = -1;
    new_file(m);
    view_commit_model(app->ev, false);

    view_dispatcher_add_view(app->vd, AppViewEditor, app->ev);

    app->ti = text_input_alloc();
    view_dispatcher_add_view(app->vd, AppViewText, text_input_get_view(app->ti));

    app->ni = number_input_alloc();
    view_dispatcher_add_view(app->vd, AppViewNum, number_input_get_view(app->ni));

    Gui* gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(app->vd, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(app->vd, AppViewEditor);
    view_dispatcher_run(app->vd);

    m = (Model*)view_get_model(app->ev);
    drop_work(m);
    view_commit_model(app->ev, false);

    view_dispatcher_remove_view(app->vd, AppViewEditor);
    view_dispatcher_remove_view(app->vd, AppViewText);
    view_dispatcher_remove_view(app->vd, AppViewNum);
    view_free(app->ev);
    text_input_free(app->ti);
    number_input_free(app->ni);
    view_dispatcher_free(app->vd);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
