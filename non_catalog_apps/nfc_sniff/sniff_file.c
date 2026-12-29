/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_file.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* Never runs during a capture: keep it small so the capture ring can be larger. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

void sniff_file_open(
    SniffFile* f,
    Storage* storage,
    const char* name,
    const char* extension,
    void* work,
    bool write) {
    char path[100];
    snprintf(path, sizeof(path), APP_DATA_PATH("%s%s"), name, extension);
    memset(f, 0, sizeof(*f));
    f->data = work;
    f->write = write;
    f->file = storage_file_alloc(storage);
    f->ok = storage_file_open(
        f->file,
        path,
        write ? FSAM_WRITE : FSAM_READ,
        write ? FSOM_CREATE_NEW : FSOM_OPEN_EXISTING);
}

static void sniff_file_flush(SniffFile* f) {
    f->ok = f->ok && storage_file_write(f->file, f->data, f->used) == f->used;
    f->used = 0;
}

bool sniff_file_close(SniffFile* f) {
    if(f->write) {
        sniff_file_flush(f);
        f->ok = f->ok && storage_file_sync(f->file);
    }
    /* Storage requires close even when open failed. */
    const bool closed = storage_file_close(f->file);
    storage_file_free(f->file);
    return closed && f->ok;
}

void sniff_print(SniffFile* f, const char* format, ...) {
    for(unsigned attempt = 0; f->ok; attempt++) {
        const size_t room = SNIFF_FILE_BUFFER - f->used;
        va_list args;
        va_start(args, format);
        const int n = vsnprintf(f->data + f->used, room, format, args);
        va_end(args);
        if(n >= 0 && (size_t)n < room) {
            f->used += n;
            return;
        }
        if(attempt)
            f->ok = false; /* longer than the whole buffer */
        else
            sniff_file_flush(f);
    }
}

void sniff_print_trace(SniffFile* f, const SniffLog* log) {
    static const char* const integrity[] = {"--", "OK", "DIFF"};
    for(size_t i = 0; f->ok && i < log->count; i++) {
        SniffLogView v;
        char title[SNIFF_TITLE_BYTES];
        if(!sniff_log_get(log, i, &v)) {
            f->ok = false;
            return;
        }
        sniff_log_title(log, i, &v, title);
        const unsigned odd = v.bits % 8U;
        const size_t cells = v.size + !!odd + v.truncated;
        sniff_print(
            f,
            "Trace %04X: %c | %10llu | %10llu ",
            (unsigned)i,
            v.direction == 'C' ? 'T' : v.direction,
            (unsigned long long)v.start,
            (unsigned long long)v.end);
        for(size_t row = 0; !row || row < cells; row += SNIFF_FILE_CELLS) {
            if(row) sniff_print(f, "%40s", "");
            sniff_print(f, "| ");
            for(size_t k = row; k < row + SNIFF_FILE_CELLS; k++) {
                if(k < v.size)
                    sniff_print(
                        f,
                        "%02X%c",
                        v.data[k],
                        v.parity_bad && v.parity_bad[k / 8U] & (1U << (k % 8U)) ? '!' : ' ');
                else if(odd && k == v.size)
                    sniff_print(f, "(%u)", odd);
                else
                    sniff_print(f, k < cells ? "..." : "   ");
            }
            if(row)
                sniff_print(f, "|\n");
            else
                sniff_print(
                    f,
                    "| CRC: %-4s | BCC: %-4s | %s |\n",
                    /* Encrypted messages have no readable CRC: a mismatch says nothing. */
                    integrity[sniff_log_login_step(log, i, &v) ? SniffIntegrityNA : v.crc],
                    integrity[v.bcc],
                    title);
        }
    }
}

static int sniff_next(SniffFile* f) {
    if(f->at == f->used) {
        f->at = 0;
        f->used = storage_file_read(f->file, f->data, SNIFF_FILE_BUFFER);
    }
    f->next = f->used ? (uint8_t)f->data[f->at++] : -1;
    return f->next;
}

static void sniff_skip_gap(SniffFile* f) {
    while(f->next == ' ' || f->next == '|')
        sniff_next(f);
}

static bool sniff_read_number(SniffFile* f, uint64_t* value) {
    sniff_skip_gap(f);
    *value = 0;
    unsigned digits = 0;
    for(; f->next >= '0' && f->next <= '9' && digits < 19U; digits++, sniff_next(f))
        *value = *value * 10U + (unsigned)(f->next - '0');
    return digits;
}

static int sniff_hex(int c) {
    if(c >= '0' && c <= '9') return c - '0';
    c |= 0x20;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* Bytes and marks up to the next '|'. */
static bool sniff_read_cells(SniffFile* f, SniffLogView* v, uint8_t* data, uint8_t* parity) {
    for(; f->next != '|'; sniff_next(f)) {
        const int high = sniff_hex(f->next);
        if(high >= 0) {
            const int low = sniff_hex(sniff_next(f));
            if(low < 0 || v->size == SNIFF_LONG_FRAME_BYTES) return false;
            data[v->size++] = high << 4 | low;
            v->bits = v->size * 8U;
        } else if(f->next == '!' && v->size) {
            parity[(v->size - 1U) / 8U] |= 1U << ((v->size - 1U) % 8U);
            v->parity_errors++;
        } else if(f->next == '(' && v->size) {
            const int bits = sniff_next(f) - '0';
            if(bits < 1 || bits > 7 || sniff_next(f) != ')') return false;
            v->bits = (v->size - 1U) * 8U + bits;
        } else if(f->next == '.') {
            v->truncated = true;
        } else if(f->next != ' ') {
            return false; /* also the end of the line or file */
        }
    }
    return true;
}

static void sniff_next_line(SniffFile* f) {
    while(f->next >= 0 && f->next != '\n')
        sniff_next(f);
    sniff_next(f);
}

/* One message, from after "Trace 0000:" to the start of the next one. */
static bool sniff_read_message(SniffFile* f, SniffLog* log) {
    uint8_t* const data = (uint8_t*)f->data + SNIFF_FILE_BUFFER;
    uint8_t* const parity = data + SNIFF_LONG_FRAME_BYTES;
    memset(parity, 0, SNIFF_LONG_FRAME_BYTES / 8U);
    SniffLogView v = {.data = data, .parity_bad = parity};
    sniff_next(f);
    sniff_skip_gap(f);
    if(f->next == 'C') return false;
    v.direction = f->next == 'T' ? 'C' : f->next; /* others are refused by the log */
    sniff_next(f);
    if(!sniff_read_number(f, &v.start) || !sniff_read_number(f, &v.end)) return false;
    while(f->next == ' ')
        sniff_next(f);
    if(f->next != '|') return false;
    sniff_next(f);
    if(!sniff_read_cells(f, &v, data, parity)) return false;
    /* A line that starts with a space continues the bytes. */
    for(sniff_next_line(f); f->next == ' '; sniff_next_line(f)) {
        sniff_skip_gap(f);
        if(!sniff_read_cells(f, &v, data, parity)) return false;
    }
    return sniff_log_append_data(log, &v); /* checks everything else */
}

bool sniff_file_read(SniffFile* f, SniffLog* log, uint32_t* count, uint32_t* ms) {
    memset(log, 0, sizeof(*log));
    *count = *ms = 0;
    if(!f->ok) return false;
    for(const char* p = "Filetype: Flipper NFC sniff\nVersion: 1\n"; *p; p++) {
        if(sniff_next(f) == '\r') sniff_next(f); /* saved again by a Windows editor */
        if(f->next != *p) return false;
    }
    sniff_next(f);
    while(f->next >= 0) {
        char key[12];
        size_t n = 0;
        for(; f->next >= ' ' && f->next != ':'; sniff_next(f))
            if(n < sizeof(key) - 1U) key[n++] = f->next;
        key[n] = 0;
        if(f->next == ':' && !strncmp(key, "Trace ", 6)) {
            if(!sniff_read_message(f, log)) return false;
            continue; /* already at the next line */
        }
        if(f->next == ':' && (!strcmp(key, "Traces") || !strcmp(key, "Duration ms"))) {
            uint64_t number;
            sniff_next(f);
            if(!sniff_read_number(f, &number)) return false;
            *(key[0] == 'T' ? count : ms) = number;
        }
        sniff_next_line(f);
    }
    return sniff_log_validate(log);
}

SniffProtocol sniff_file_protocol(SniffFile* f) {
    f->data[f->ok ? storage_file_read(f->file, f->data, SNIFF_FILE_BUFFER - 1U) : 0U] = 0;
    /* The bytes of a message cannot spell this. */
    if(strstr(f->data, "\nProtocol: ISO15693")) return SniffProtocol15693;
    if(strstr(f->data, "\nProtocol: FeliCa")) return SniffProtocolFelica;
    if(strstr(f->data, "\nProtocol: ISO14443-3B")) return SniffProtocol14443B;
    return SniffProtocol14443A;
}

/* Typed names first, from A to Z, then dates with the newest first. */
static bool sniff_file_before(const char* a, const char* b) {
    return a[0] > '9' && b[0] > '9' ? strcasecmp(a, b) < 0 : strcmp(a, b) > 0;
}

size_t sniff_file_list(Storage* storage, char (*names)[SNIFF_NAME_BYTES], size_t max) {
    const size_t extension = sizeof(SNIFF_FILE_EXTENSION) - 1U;
    char name[SNIFF_NAME_BYTES + sizeof(SNIFF_FILE_EXTENSION) - 1U];
    FileInfo info;
    size_t count = 0;
    File* folder = storage_file_alloc(storage);
    if(storage_dir_open(folder, STORAGE_APP_DATA_PATH_PREFIX)) {
        while(storage_dir_read(folder, &info, name, sizeof(name))) {
            const size_t size = strlen(name);
            /* ".name" is what a Mac leaves beside a copied file. */
            if(file_info_is_dir(&info) || name[0] == '.' || size <= extension ||
               strcmp(name + size - extension, SNIFF_FILE_EXTENSION))
                continue;
            name[size - extension] = 0;
            size_t at = 0;
            while(at < count && sniff_file_before(names[at], name))
                at++;
            if(at == max) continue;
            if(count < max) count++;
            memmove(names[at + 1U], names[at], (count - at - 1U) * SNIFF_NAME_BYTES);
            strlcpy(names[at], name, SNIFF_NAME_BYTES);
        }
    }
    storage_dir_close(folder);
    storage_file_free(folder);
    return count;
}
