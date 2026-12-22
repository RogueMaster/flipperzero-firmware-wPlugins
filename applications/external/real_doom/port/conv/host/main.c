// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the converter on a PC, to check it against the Python tools.
//   fzconv doom1.wad FZDOOM.WAD

#include <stdio.h>
#include <stdlib.h>

#include "../fzconv.h"

static unsigned long reads, writes, read_bytes;

static bool rd(void* ctx, uint32_t pos, void* buf, uint32_t len) {
    reads++, read_bytes += len;
    FILE* f = ((FILE**)ctx)[0];
    return fseek(f, pos, SEEK_SET) == 0 && fread(buf, 1, len, f) == len;
}

static bool wr(void* ctx, uint32_t pos, const void* buf, uint32_t len) {
    writes++;
    FILE* f = ((FILE**)ctx)[1];
    return fseek(f, pos, SEEK_SET) == 0 && fwrite(buf, 1, len, f) == len;
}

static FILE* scratch;

static bool dwr(void* ctx, uint32_t pos, const void* buf, uint32_t len) {
    (void)ctx;
    return fseek(scratch, pos, SEEK_SET) == 0 && fwrite(buf, 1, len, scratch) == len;
}

static bool drd(void* ctx, uint32_t pos, void* buf, uint32_t len) {
    (void)ctx;
    return fseek(scratch, pos, SEEK_SET) == 0 && fread(buf, 1, len, scratch) == len;
}

int main(int argc, char** argv) {
    if(argc < 3) {
        fprintf(stderr, "usage: fzconv IWAD OUT\n");
        return 2;
    }
    FILE* files[2] = {fopen(argv[1], "rb"), fopen(argv[2], "w+b")};
    if(!files[0] || !files[1]) {
        fprintf(stderr, "cannot open the files\n");
        return 1;
    }
    fseek(files[0], 0, SEEK_END);
    scratch = tmpfile();
    fzconv_io_t io = {files, (uint32_t)ftell(files[0]), rd, wr, NULL, dwr, drd};
    char error[96];
    const bool ok = fzconv_run(&io, FZCONV_ALL, error, sizeof(error));
    fclose(files[0]);
    fclose(files[1]);
#if defined TRACK_PEAK
    extern size_t track_peak;
    extern char track_peak_where[];
    fprintf(stderr, "peak heap %zu bytes at %s\n", track_peak, track_peak_where);
    fprintf(stderr, "%lu reads (%lu KB), %lu writes\n", reads, read_bytes / 1024, writes);
#endif
    if(!ok) {
        fprintf(stderr, "fzconv: %s\n", error);
        return 1;
    }
    return 0;
}
