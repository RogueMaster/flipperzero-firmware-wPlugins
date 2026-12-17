/* SPDX-License-Identifier: GPL-2.0-only */
#include "nand_notice.h"
#include <string.h>

void nand_notice(DialogsApp* dialogs, const char* title, const char* text) {
    const char* next = text;
    do {
        char page[88];
        size_t used = 0;
        for(unsigned line = 0; line < 3 && *next; ++line) {
            unsigned col = 0;
            while(col < 20 && next[col] && next[col] != '\n')
                ++col;
            if(col == 20 && next[col] && next[col] != '\n' && next[col] != ' ') {
                unsigned split = col;
                while(split && next[split] != ' ')
                    --split;
                if(split) col = split;
            }
            memcpy(page + used, next, col);
            used += col;
            next += col;
            if(*next == '\n' || *next == ' ') ++next;
            if(*next && line < 2) page[used++] = '\n';
        }
        page[used] = 0;
        DialogMessage* message = dialog_message_alloc();
        dialog_message_set_header(message, title, 64, 0, AlignCenter, AlignTop);
        dialog_message_set_text(message, page, 64, 31, AlignCenter, AlignCenter);
        dialog_message_set_buttons(message, NULL, *next ? "Next" : "OK", NULL);
        DialogMessageButton result = dialog_message_show(dialogs, message);
        dialog_message_free(message);
        if(result != DialogMessageButtonCenter) break;
    } while(*next);
}
