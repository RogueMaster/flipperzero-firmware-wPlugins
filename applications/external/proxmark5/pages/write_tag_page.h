#ifndef WRITE_TAG_PAGE_H
#define WRITE_TAG_PAGE_H

#include <furi.h>
#include <gui/view.h>

typedef struct WriteTagPage WriteTagPage;
typedef void (*WriteTagPageBackCallback)(void* context);

WriteTagPage*
    write_tag_page_create(WriteTagPageBackCallback back_callback, void* back_callback_context);
void write_tag_page_free(WriteTagPage* page);
View* write_tag_page_get_view(WriteTagPage* page);
void write_tag_page_tick(WriteTagPage* page);
void write_tag_page_stop(WriteTagPage* page);
void write_tag_page_stop_worker(WriteTagPage* page);

// Prepare to write a 5-byte EM4100 ID onto a T5577 blank. Opens in the Ready
// state ("place blank, press Write"); the write itself starts on the Write key.
void write_tag_page_set_em4100(WriteTagPage* page, const uint8_t* id);

#endif // WRITE_TAG_PAGE_H
