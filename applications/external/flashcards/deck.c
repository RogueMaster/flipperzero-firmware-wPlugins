#include "deck.h"
#include "lang.h"
#include <furi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PROGRESS_MAGIC  0x3142424D /* "MBB1" */
#define PROGRESS_HEADER 16
#define PROGRESS_RECORD 12
#define GLYPH_LINE      75 /* "@" + 6 Codepoint + 2 Breite + 1 Art + 64 Bitmap + "\n" */
#define HEAP_RESERVE    (24 * 1024)

/* ---------- Gepufferter Leser ---------- */

typedef struct {
    File* file;
    uint32_t base;
    uint16_t len;
    uint16_t pos;
    uint8_t buf[512];
} Reader;

static void reader_start(Reader* r, File* file, uint32_t offset) {
    r->file = file;
    r->base = offset;
    r->len = 0;
    r->pos = 0;
    storage_file_seek(file, offset, true);
}

static int reader_peek(Reader* r) {
    if(r->pos == r->len) {
        r->base += r->len;
        r->pos = 0;
        r->len = (uint16_t)storage_file_read(r->file, r->buf, sizeof(r->buf));
        if(r->len == 0) return -1;
    }
    return r->buf[r->pos];
}

static int reader_get(Reader* r) {
    const int c = reader_peek(r);
    if(c >= 0) r->pos++;
    return c;
}

static uint32_t reader_tell(const Reader* r) {
    return r->base + r->pos;
}

static void reader_line(Reader* r, char* out, size_t size) {
    size_t n = 0;
    int c;
    while((c = reader_get(r)) >= 0 && c != '\n') {
        if(c != '\r' && n + 1 < size) out[n++] = (char)c;
    }
    out[n] = '\0';
}

/* ---------- Kopfzeilen ---------- */

static bool starts_with(const char* s, const char* prefix, const char** rest) {
    const size_t n = strlen(prefix);
    if(strncmp(s, prefix, n) != 0) return false;
    *rest = s + n;
    return true;
}

static char parse_separator(const char* name) {
    static const struct {
        const char* name;
        char c;
    } known[] = {
        {"tab", '\t'},
        {"comma", ','},
        {"semicolon", ';'},
        {"pipe", '|'},
        {"space", ' '},
        {"colon", ':'}};
    for(size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
        if(strcasecmp(name, known[i].name) == 0) return known[i].c;
    }
    return name[0] ? name[0] : '\t';
}

static void skip_column(DeckFormat* f, long column) {
    if(column >= 1 && column <= 32) f->skip_columns |= 1UL << (column - 1);
}

static void utf8_cut(char* s) {
    /* Halbes Zeichen am Ende entfernen. */
    size_t n = strlen(s);
    size_t back = 0;
    while(back < 4 && back < n && ((uint8_t)s[n - 1 - back] & 0xC0) == 0x80)
        back++;
    if(back >= n) return;
    const uint8_t lead = (uint8_t)s[n - 1 - back];
    const size_t need = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
    if(back < need) s[n - 1 - back] = '\0';
}

static void set_title(char* title, size_t size, const char* value) {
    /* "Sprachen::Spanisch" wird zu "Spanisch". */
    const char* last = value;
    for(const char* p = value; (p = strstr(p, "::")) != NULL; p += 2)
        last = p + 2;
    strlcpy(title, *last ? last : value, size);
    utf8_cut(title);
}

static void title_from_file(char* title, size_t size, const char* file_name) {
    strlcpy(title, file_name, size);
    char* dot = strrchr(title, '.');
    if(dot) *dot = '\0';
    for(char* p = title; *p; p++) {
        if(*p == '_') *p = ' ';
    }
    utf8_cut(title);
}

static void read_header(Reader* r, DeckFormat* f, char* title, size_t title_size) {
    char line[128];
    const char* v;
    bool has_separator = false;
    memset(f, 0, sizeof(*f));
    f->separator = '\t';

    if(reader_peek(r) == 0xEF) { /* UTF-8-Kennung am Dateianfang */
        reader_get(r);
        reader_get(r);
        reader_get(r);
    }
    while(reader_peek(r) == '#') {
        reader_line(r, line, sizeof(line));
        if(starts_with(line, "#separator:", &v)) {
            f->separator = parse_separator(v);
            has_separator = true;
        } else if(starts_with(line, "#html:", &v)) {
            f->html = strcasecmp(v, "true") == 0;
        } else if(starts_with(line, "#deck:", &v)) {
            if(*v) set_title(title, title_size, v);
        } else if(starts_with(line, "#guid column:", &v)) {
            f->key_column = (int8_t)strtol(v, NULL, 10);
            skip_column(f, f->key_column);
        } else if(starts_with(line, "#srs column:", &v)) {
            f->srs_column = (int8_t)strtol(v, NULL, 10);
            skip_column(f, f->srs_column);
        } else if(
            starts_with(line, "#notetype column:", &v) || starts_with(line, "#deck column:", &v) ||
            starts_with(line, "#tags column:", &v)) {
            skip_column(f, strtol(v, NULL, 10));
        } else if(starts_with(line, "#glyphs:", &v)) {
            f->glyph_count = (uint16_t)strtoul(v, NULL, 10);
            f->glyph_offset = reader_tell(r);
            const uint32_t after = f->glyph_offset + (uint32_t)f->glyph_count * GLYPH_LINE;
            reader_start(r, r->file, after);
        }
    }
    f->data_offset = reader_tell(r);

    if(!has_separator) {
        /* Ohne Angabe entscheidet die erste Zeile: Tab vor Semikolon vor Komma. */
        reader_line(r, line, sizeof(line));
        if(!strchr(line, '\t')) {
            if(strchr(line, ';')) {
                f->separator = ';';
            } else if(strchr(line, ',')) {
                f->separator = ',';
            }
        }
        reader_start(r, r->file, f->data_offset);
    }
}

static void start_day(Deck* deck, SrsClock now) {
    if(deck->stats.day == now.today) return;
    deck->stats.day = now.today;
    deck->stats.new_done = 0;
    deck->stats.reviews_done = 0;
}

/* ---------- Eine Karte lesen ---------- */

typedef struct {
    char* front; /* NULL = nur pruefen */
    char* back;
    size_t size; /* Groesse je Puffer */
    uint32_t key;
    uint32_t offset;
    bool has_front;
    char srs[32];
} Record;

typedef struct {
    char* buf;
    size_t size;
    size_t len;
} Sink;

static void sink_put(Sink* sink, char c) {
    if(sink->buf && sink->len + 1 < sink->size) sink->buf[sink->len++] = c;
}

static uint32_t hash_byte(uint32_t h, uint8_t c) {
    return (h ^ c) * 16777619UL;
}

/* Liest einen Datensatz mit CSV-Regeln: "..." darf Umbrueche enthalten, "" ist ein ". */
static bool read_record(Reader* r, const DeckFormat* f, Record* rec) {
    int c;
    while((c = reader_peek(r)) == '\n' || c == '\r' || c == '#') {
        if(c == '#') {
            char ignored[2];
            reader_line(r, ignored, sizeof(ignored));
        } else {
            reader_get(r);
        }
    }
    if(c < 0) return false;

    rec->offset = reader_tell(r);
    rec->has_front = false;
    rec->srs[0] = '\0';
    Sink front = {rec->front, rec->size, 0};
    Sink back = {rec->back, rec->size, 0};
    Sink srs = {rec->srs, sizeof(rec->srs), 0};
    uint32_t key = 2166136261UL;
    int column = 0;
    int text_column = 0;
    bool end = false;

    while(!end) {
        column++;
        const bool skipped = column <= 32 && (f->skip_columns & (1UL << (column - 1)));
        if(!skipped) text_column++;
        const bool is_front = !skipped && text_column == 1;
        const bool is_back = !skipped && text_column > 1;
        const bool is_key = f->key_column ? column == f->key_column : is_front;
        const bool is_srs = column == f->srs_column;
        bool quoted = reader_peek(r) == '"';
        bool first = true;
        if(quoted) reader_get(r);

        while(true) {
            c = reader_get(r);
            if(c < 0) {
                end = true;
                break;
            }
            if(quoted) {
                if(c == '"') {
                    if(reader_peek(r) == '"') {
                        reader_get(r);
                    } else {
                        quoted = false;
                        continue;
                    }
                }
            } else {
                if(c == f->separator) break;
                if(c == '\n') {
                    end = true;
                    break;
                }
            }
            if(c == '\r') continue;
            if(is_key) key = hash_byte(key, (uint8_t)c);
            if(is_srs) sink_put(&srs, (char)c);
            if(is_front) {
                if(c != ' ' && c != '\t' && c != '\n') rec->has_front = true;
                sink_put(&front, (char)c);
            } else if(is_back) {
                if(first && text_column > 2) sink_put(&back, '\n');
                first = false;
                sink_put(&back, (char)c);
            }
        }
    }
    if(front.buf) front.buf[front.len] = '\0';
    if(back.buf) back.buf[back.len] = '\0';
    srs.buf[srs.len] = '\0';
    rec->key = key;
    return true;
}

/* Lernstand aus der Anki-Datei: "Status:Faellig:Intervall:Faktor" */
static bool parse_seed(const char* s, SrsClock now, Srs* out) {
    unsigned long v[4];
    for(int i = 0; i < 4; i++) {
        char* end;
        v[i] = strtoul(s, &end, 10);
        if(end == s || *end != (i < 3 ? ':' : '\0')) return false;
        s = end + 1;
    }
    if(v[0] < CardLearning || v[0] > CardRelearning || v[1] > 0xFFFF) return false;
    srs_init(out);
    out->state = (uint8_t)v[0];
    out->due = out->state == CardReview ? (uint16_t)v[1] : now.minute;
    out->ivl = (uint16_t)(v[2] > SRS_IVL_MAX ? SRS_IVL_MAX : v[2]);
    out->ease = (uint16_t)(v[3] < SRS_EASE_MIN ? SRS_EASE_START : v[3] > 9000 ? 9000 : v[3]);
    return true;
}

/* ---------- Lernstand-Datei ---------- */

static void deck_path(const Deck* deck, char* out, size_t size) {
    snprintf(out, size, "%s/%s", FLASHCARDS_DIR, deck->file_name);
}

static void progress_path(const Deck* deck, char* out, size_t size) {
    snprintf(out, size, "%s/%s.mbp", FLASHCARDS_PROGRESS_DIR, deck->file_name);
}

static void pack_header(const Deck* deck, uint8_t out[PROGRESS_HEADER]) {
    const uint32_t magic = PROGRESS_MAGIC;
    memcpy(out, &magic, 4);
    memcpy(out + 4, &deck->stats, sizeof(DayStats));
    memcpy(out + 12, &deck->count, 4);
}

static void pack_card(const Card* card, uint8_t out[PROGRESS_RECORD]) {
    memcpy(out, &card->key, 4);
    memcpy(out + 4, &card->srs, sizeof(Srs));
}

bool deck_save_all(Deck* deck) {
    char path[DECK_PATH_MAX];
    char temp[DECK_PATH_MAX + 4];
    uint8_t buf[PROGRESS_RECORD * 32];
    progress_path(deck, path, sizeof(path));
    snprintf(temp, sizeof(temp), "%s.neu", path);

    /* Erst vollstaendig danebenschreiben, dann austauschen: Ein leerer Akku
       mitten im Speichern kostet so nicht den alten Lernstand. */
    File* file = storage_file_alloc(deck->storage);
    bool ok = storage_file_open(file, temp, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(ok) {
        uint8_t header[PROGRESS_HEADER];
        pack_header(deck, header);
        ok = storage_file_write(file, header, sizeof(header)) == sizeof(header);
        size_t used = 0;
        for(uint32_t i = 0; ok && i < deck->count; i++) {
            pack_card(deck_card(deck, i), buf + used);
            used += PROGRESS_RECORD;
            if(used == sizeof(buf) || i + 1 == deck->count) {
                ok = storage_file_write(file, buf, used) == used;
                used = 0;
            }
        }
        ok = storage_file_sync(file) && ok;
    }
    storage_file_close(file);
    storage_file_free(file);
    if(!ok) {
        storage_common_remove(deck->storage, temp);
        return false;
    }
    storage_common_remove(deck->storage, path);
    return storage_common_rename(deck->storage, temp, path) == FSE_OK;
}

bool deck_save_card(Deck* deck, uint32_t index) {
    char path[DECK_PATH_MAX];
    uint8_t header[PROGRESS_HEADER];
    uint8_t record[PROGRESS_RECORD];
    progress_path(deck, path, sizeof(path));
    pack_header(deck, header);
    pack_card(deck_card(deck, index), record);

    File* file = storage_file_alloc(deck->storage);
    const bool ok = storage_file_open(file, path, FSAM_READ_WRITE, FSOM_OPEN_EXISTING) &&
                    storage_file_seek(file, PROGRESS_HEADER + index * PROGRESS_RECORD, true) &&
                    storage_file_write(file, record, sizeof(record)) == sizeof(record) &&
                    storage_file_seek(file, 0, true) &&
                    storage_file_write(file, header, sizeof(header)) == sizeof(header);
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}

/* Liefert true, wenn die Datei bereits genau zum geladenen Stapel passt. */
static bool load_progress(Deck* deck) {
    char path[DECK_PATH_MAX];
    uint8_t buf[PROGRESS_RECORD * 32];
    progress_path(deck, path, sizeof(path));
    if(!storage_file_exists(deck->storage, path)) {
        /* Beim letzten Mal zwischen Loeschen und Umbenennen unterbrochen? */
        char temp[DECK_PATH_MAX + 4];
        snprintf(temp, sizeof(temp), "%s.neu", path);
        if(!storage_file_exists(deck->storage, temp)) return false;
        storage_common_rename(deck->storage, temp, path);
    }

    File* file = storage_file_alloc(deck->storage);
    bool same = false;
    uint32_t header[4];
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(file, header, sizeof(header)) == sizeof(header) &&
       header[0] == PROGRESS_MAGIC) {
        memcpy(&deck->stats, &header[1], sizeof(DayStats));
        same = header[3] == deck->count;
        uint32_t row = 0;
        uint32_t hint = 0;
        size_t got;
        while((got = storage_file_read(file, buf, sizeof(buf))) >= PROGRESS_RECORD) {
            for(size_t at = 0; at + PROGRESS_RECORD <= got; at += PROGRESS_RECORD, row++) {
                Card saved;
                memcpy(&saved.key, buf + at, 4);
                memcpy(&saved.srs, buf + at + 4, sizeof(Srs));
                /* Normalfall: gleiche Stelle. Sonst ab dem letzten Treffer suchen. */
                uint32_t found = deck->count;
                if(row < deck->count && deck_card(deck, row)->key == saved.key) {
                    found = row;
                } else {
                    same = false;
                    for(uint32_t n = 0; n < deck->count; n++) {
                        const uint32_t i = (hint + n) % deck->count;
                        if(deck_card(deck, i)->key == saved.key) {
                            found = i;
                            break;
                        }
                    }
                }
                if(found == deck->count) continue;
                hint = found + 1;
                Card* card = deck_card(deck, found);
                if(!deck->stats.ignore_import && srs_is_newer(&card->srs, &saved.srs)) {
                    same = false; /* Der importierte Stand ist aktueller. */
                } else {
                    card->srs = saved.srs;
                }
            }
        }
        if(row != deck->count) same = false;
    }
    storage_file_close(file);
    storage_file_free(file);
    return same;
}

/* ---------- Stapel ---------- */

bool deck_is_supported(const char* file_name) {
    const char* dot = strrchr(file_name, '.');
    if(!dot || dot == file_name || file_name[0] == '.') return false;
    return strcasecmp(dot, ".txt") == 0 || strcasecmp(dot, ".tsv") == 0 ||
           strcasecmp(dot, ".csv") == 0;
}

void deck_read_title(Storage* storage, const char* file_name, char* title, size_t size) {
    char path[DECK_PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", FLASHCARDS_DIR, file_name);
    title_from_file(title, size, file_name);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        Reader* r = malloc(sizeof(Reader));
        DeckFormat format;
        reader_start(r, file, 0);
        read_header(r, &format, title, size);
        free(r);
    }
    storage_file_close(file);
    storage_file_free(file);
}

Deck* deck_alloc(Storage* storage) {
    Deck* deck = malloc(sizeof(Deck));
    memset(deck, 0, sizeof(Deck));
    deck->storage = storage;
    deck->file = storage_file_alloc(storage);
    return deck;
}

void deck_free(Deck* deck) {
    storage_file_close(deck->file);
    storage_file_free(deck->file);
    for(size_t i = 0; i < DECK_MAX_CARDS / DECK_CHUNK; i++)
        free(deck->chunks[i]);
    free(deck->glyphs.items);
    free(deck);
}

Card* deck_card(Deck* deck, uint32_t index) {
    return &deck->chunks[index / DECK_CHUNK][index % DECK_CHUNK];
}

static bool append_card(Deck* deck, const Record* rec, SrsClock now) {
    if(deck->count >= DECK_MAX_CARDS) return false;
    const uint32_t chunk = deck->count / DECK_CHUNK;
    if(!deck->chunks[chunk]) {
        /* malloc bricht auf dem Flipper bei Speichermangel hart ab, also vorher fragen. */
        const size_t need = DECK_CHUNK * sizeof(Card);
        if(memmgr_get_free_heap() < need + HEAP_RESERVE) return false;
        if(memmgr_heap_get_max_free_block() < need + 1024) return false;
        deck->chunks[chunk] = malloc(need);
    }
    Card* card = deck_card(deck, deck->count++);
    card->offset = rec->offset;
    card->key = rec->key;
    if(!parse_seed(rec->srs, now, &card->srs)) srs_init(&card->srs);
    return true;
}

DeckError deck_open(Deck* deck, const char* file_name, SrsClock now) {
    char path[DECK_PATH_MAX];
    strlcpy(deck->file_name, file_name, sizeof(deck->file_name));
    title_from_file(deck->title, sizeof(deck->title), file_name);
    deck_path(deck, path, sizeof(path));
    if(!storage_file_open(deck->file, path, FSAM_READ, FSOM_OPEN_EXISTING)) return DeckErrorOpen;

    Reader* r = malloc(sizeof(Reader));
    reader_start(r, deck->file, 0);
    read_header(r, &deck->format, deck->title, sizeof(deck->title));
    Record rec = {0};
    while(read_record(r, &deck->format, &rec)) {
        if(!rec.has_front) continue;
        if(!append_card(deck, &rec, now)) {
            deck->truncated = true;
            break;
        }
    }
    free(r);
    if(deck->count == 0) return DeckErrorEmpty;

    if(deck->format.glyph_count) deck->glyphs.items = malloc(TEXT_GLYPH_CACHE * sizeof(ExtGlyph));

    const bool same = load_progress(deck);
    start_day(deck, now);
    if(!same && !deck_save_all(deck)) return DeckErrorSave;
    return DeckOk;
}

/* ---------- Zusatzzeichen ---------- */

static uint32_t parse_hex(const char* s, uint8_t digits) {
    uint32_t v = 0;
    while(digits--) {
        const char c = *s++;
        v = (v << 4) | (uint32_t)(c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
    }
    return v;
}

static void load_glyph(Deck* deck, uint32_t cp) {
    char line[GLYPH_LINE];
    uint16_t low = 0;
    uint16_t high = deck->format.glyph_count;
    while(low < high) {
        const uint16_t mid = (uint16_t)((low + high) / 2);
        storage_file_seek(
            deck->file, deck->format.glyph_offset + (uint32_t)mid * GLYPH_LINE, true);
        if(storage_file_read(deck->file, line, sizeof(line)) != sizeof(line)) return;
        if(line[0] != '@') return;
        const uint32_t here = parse_hex(line + 1, 6);
        if(here == cp) {
            ExtGlyph* g = &deck->glyphs.items[deck->glyphs.count++];
            g->cp = cp;
            g->width = (uint8_t)parse_hex(line + 7, 2);
            g->big = line[9] == 'b';
            for(uint8_t i = 0; i < 32; i++)
                g->rows[i] = (uint8_t)parse_hex(line + 10 + i * 2, 2);
            return;
        }
        if(here < cp) {
            low = (uint16_t)(mid + 1);
        } else {
            high = mid;
        }
    }
}

static bool glyph_cached(const Deck* deck, uint32_t cp) {
    for(uint16_t i = 0; i < deck->glyphs.count; i++) {
        if(deck->glyphs.items[i].cp == cp) return true;
    }
    return false;
}

static bool load_glyphs_once(Deck* deck, const char* text) {
    const char* end = text + strlen(text);
    while(text < end) {
        const uint32_t cp = text_next(&text, end);
        if(cp < 0x80 || text_is_builtin(cp) || glyph_cached(deck, cp)) continue;
        if(deck->glyphs.count >= TEXT_GLYPH_CACHE) return false;
        load_glyph(deck, cp);
    }
    return true;
}

static void load_glyphs(Deck* deck, const char* text) {
    if(!deck->glyphs.items) return;
    if(load_glyphs_once(deck, text)) return;
    /* Cache voll mit Zeichen frueherer Karten: leeren und nur diese Karte laden. */
    deck->glyphs.count = 0;
    load_glyphs_once(deck, text);
}

bool deck_read_card(
    Deck* deck,
    uint32_t index,
    bool swap_sides,
    char* text,
    size_t size,
    size_t* answer_at) {
    Reader* r = malloc(sizeof(Reader));
    char* front = malloc(DECK_FIELD_MAX);
    char* back = malloc(DECK_FIELD_MAX);
    Record rec = {.front = front, .back = back, .size = DECK_FIELD_MAX};
    front[0] = back[0] = '\0';
    reader_start(r, deck->file, deck_card(deck, index)->offset);
    const bool ok = read_record(r, &deck->format, &rec);
    char* sides[2] = {front, back};
    for(int i = 0; i < 2; i++) {
        utf8_cut(sides[i]);
        if(deck->format.html) text_strip_html(sides[i]);
        for(char* p = sides[i]; *p; p++) {
            if((uint8_t)*p < ' ' && *p != '\n') *p = ' ';
        }
        text_trim(sides[i]);
    }
    const bool swap = swap_sides && back[0];
    const char* question = swap ? back : front;
    const char* answer = swap ? front : back;
    snprintf(
        text, size, "%s\n%c\n%s", question, TEXT_SEPARATOR, answer[0] ? answer : tr(StrEmptySide));
    const char* mark = strchr(text, TEXT_SEPARATOR);
    *answer_at = mark ? (size_t)(mark - text) : strlen(text);
    free(back);
    free(front);
    free(r);
    load_glyphs(deck, text);
    return ok;
}

/* ---------- Auswahl ---------- */

static uint16_t new_left(const Deck* deck, uint16_t new_per_day, uint32_t available) {
    const uint32_t limit =
        new_per_day > deck->stats.new_done ? new_per_day - deck->stats.new_done : 0;
    return (uint16_t)(available < limit ? available : limit);
}

DeckCounts deck_counts(Deck* deck, SrsClock now, uint16_t new_per_day) {
    DeckCounts c = {0};
    uint32_t fresh = 0;
    for(uint32_t i = 0; i < deck->count; i++) {
        const Srs* s = &deck_card(deck, i)->srs;
        if(s->state == CardNew) {
            fresh++;
        } else if(srs_is_learning(s)) {
            c.learning++;
        } else if(srs_review_due(s, now)) {
            c.review++;
        }
    }
    c.fresh = new_left(deck, new_per_day, fresh);
    return c;
}

DeckStats deck_stats(Deck* deck, SrsClock now) {
    DeckStats stats = {0};
    for(uint32_t i = 0; i < deck->count; i++) {
        const Srs* s = &deck_card(deck, i)->srs;
        if(s->state == CardNew) {
            stats.fresh++;
        } else if(srs_is_learning(s)) {
            stats.learning++;
        } else {
            const int32_t days = (int32_t)s->due - now.today;
            if(s->ivl >= DECK_MATURE_DAYS) stats.mature++;
            if(days == 1) stats.tomorrow++;
            if(days >= 1 && days <= 7) stats.week++;
        }
    }
    return stats;
}

int32_t deck_pick(Deck* deck, SrsClock now, uint16_t new_per_day, uint32_t random) {
    start_day(deck, now);
    const DeckCounts counts = deck_counts(deck, now, new_per_day);
    int32_t first_new = -1;
    int32_t learning = -1;
    int32_t review = -1;
    uint16_t learning_wait = UINT16_MAX;
    uint32_t review_skip = counts.review ? random % counts.review : 0;

    for(uint32_t i = 0; i < deck->count; i++) {
        const Srs* s = &deck_card(deck, i)->srs;
        if(s->state == CardNew) {
            if(first_new < 0) first_new = (int32_t)i;
        } else if(srs_is_learning(s)) {
            const uint16_t wait = srs_learning_wait(s, now);
            if(wait < learning_wait) {
                learning_wait = wait;
                learning = (int32_t)i;
            }
        } else if(srs_review_due(s, now) && review < 0 && review_skip-- == 0) {
            review = (int32_t)i;
        }
    }
    if(learning >= 0 && learning_wait == 0) return learning;
    const uint32_t pool = (uint32_t)counts.review + counts.fresh;
    if(pool) {
        /* Neue Karten gleichmaessig unter die Wiederholungen mischen. */
        const bool take_new = (random >> 8) % pool < counts.fresh;
        return take_new ? first_new : review;
    }
    return learning; /* Nur noch wartende Lernkarten: vorziehen statt Pause machen. */
}

bool deck_reset_progress(Deck* deck) {
    for(uint32_t i = 0; i < deck->count; i++)
        srs_init(&deck_card(deck, i)->srs);
    deck->stats.new_done = 0;
    deck->stats.reviews_done = 0;
    deck->stats.ignore_import = 1;
    return deck_save_all(deck);
}

bool deck_delete(Deck* deck) {
    char path[DECK_PATH_MAX];
    storage_file_close(deck->file);
    progress_path(deck, path, sizeof(path));
    storage_common_remove(deck->storage, path);
    deck_path(deck, path, sizeof(path));
    return storage_common_remove(deck->storage, path) == FSE_OK;
}
