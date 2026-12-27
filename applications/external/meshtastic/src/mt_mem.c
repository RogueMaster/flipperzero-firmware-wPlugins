// SPDX-License-Identifier: GPL-3.0-only
#include "mt_mem.h"

#if MT_DEV

MtMem mt_mem;

void mt_mem_start(void) {
    memset(&mt_mem, 0, sizeof(mt_mem));
    mt_mem.app_thread = furi_thread_get_current_id();
    mt_mem.start_free = mt_mem.last_free = memmgr_get_free_heap();
}

void mt_mem_mark(const char* name) {
    size_t now = memmgr_get_free_heap();
    if(mt_mem.count < MT_MEM_PARTS) {
        mt_mem.part[mt_mem.count].name = name;
        mt_mem.part[mt_mem.count].bytes = (int32_t)mt_mem.last_free - (int32_t)now;
        mt_mem.count++;
    }
    mt_mem.last_free = now;
}

#endif
