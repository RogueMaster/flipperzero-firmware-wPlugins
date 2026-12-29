/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "sniff_names.h"
#include <storage/storage.h>

/* Saved traces are text in the Flipper key: value format, laid out like Proxmark's list:
 * Trace 0004: R |      start |        end | 93 70 F0! ...  | CRC: OK   | BCC: --   | name |
 *                                         | more bytes      |
 * R is the reader, T the tag, ! lost data. Times count half microseconds. "!" marks a
 * wrong parity bit, "(4)" a last byte with only 4 bits, "..." a message that was cut
 * off. Sender, times and bytes are read back; CRC, BCC and name follow from them.
 * Rows of further bytes start with a space and must not contain a colon: OFW's reader
 * takes a line without one for no key, and skips it. */
#define SNIFF_FILE_CELLS     18U /* a 16 byte page read with its CRC fits one row */
#define SNIFF_FILE_EXTENSION ".sniff"
#define SNIFF_FILE_BUFFER    1024U
/* Memory lent by the caller: file buffer, then the bytes and parity map of one message */
#define SNIFF_FILE_WORK_BYTES \
    (SNIFF_FILE_BUFFER + SNIFF_LONG_FRAME_BYTES + SNIFF_LONG_FRAME_BYTES / 8U)

typedef struct {
    File* file;
    char* data;
    uint16_t used, at;
    bool write;
    int next; /* reading: the current character, negative at the end */
    bool ok; /* writing: false after the first failure */
} SniffFile;

/* The name goes without folder and extension. Always pair with sniff_file_close(). */
void sniff_file_open(
    SniffFile* f,
    Storage* storage,
    const char* name,
    const char* extension,
    void* work,
    bool write);
/* False if anything failed since opening. */
bool sniff_file_close(SniffFile* f);

/* Adds formatted text of up to SNIFF_FILE_BUFFER characters. */
void sniff_print(SniffFile* f, const char* format, ...) __attribute__((format(printf, 2, 3)));
void sniff_print_trace(SniffFile* f, const SniffLog* log);

/* Fills the log from a file, for the protocol whose plugin is loaded. False if it is not a trace, or damaged. count is the number
 * of messages the file should have, ms the length of the recording. */
bool sniff_file_read(SniffFile* f, SniffLog* log, uint32_t* count, uint32_t* ms);

/* Which protocol an open trace is of. Uses the file up: open it again to read it. */
SniffProtocol sniff_file_protocol(SniffFile* f);

/* Names of the saved traces, last name (the newest) first. Returns how many. */
size_t sniff_file_list(Storage* storage, char (*names)[SNIFF_NAME_BYTES], size_t max);
