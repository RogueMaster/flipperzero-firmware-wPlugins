#pragma once
#include "bac.h"
#include "type_b.h"

typedef struct Reader Reader;
typedef struct {
    BStatus b_status;
    uint8_t attrib;
} LinkReport;

// Passing NULL starts the link test. It never sends a passport command.
Reader* reader_start(const char* fields);
// Called on the UI thread. The reader owns the SOD until reader_free.
bool reader_poll(
    Reader* reader,
    unsigned* percent,
    bool* active,
    bool* type_b,
    ReadStatus* status,
    CheckResult* result,
    ReadInfo* info,
    LinkReport* report);
void reader_free(Reader* reader);
