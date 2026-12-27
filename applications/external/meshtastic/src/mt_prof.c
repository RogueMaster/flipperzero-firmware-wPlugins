// SPDX-License-Identifier: GPL-3.0-only
#include "mt_prof.h"

#if MT_DEV

#include <string.h>

MtProf mt_prof;

void mt_prof_reset(void) {
    memset(&mt_prof, 0, sizeof(mt_prof));
    mt_prof.since = furi_get_tick();
}

const char* mt_prof_name(MtProfId id) {
    static const char* const names[MtProfCount] = {
        "uart isr",     "rx drain",         " decode",        " capture",      "store",
        "changed",      "draw connect",     "draw messages",  "draw message",  "draw nodes",
        "draw node",    "draw canned",      "draw alarm",     "draw sensors",  " lock wait",
        "  pb_decode",  "  handle",         "connect commit", "frame reused",  "  h telemetry",
        "  h position", "  h nodeinfo pkt", "  h text",       "  h other pkt", "  h node_info",
        "  h other",
    };
    return id < MtProfCount ? names[id] : "?";
}

#endif
