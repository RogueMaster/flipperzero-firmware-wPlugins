#include "chat.h"

#include <stdlib.h>
#include <string.h>

static bool matches(const Message* m, const char* channel) {
    return !channel[0] || !strcmp(m->channel, channel);
}

size_t chat_count(const Chat* chat, const char* channel) {
    size_t n = 0;
    for(size_t i = 0; i < chat->count; i++)
        n += matches(chat->messages[i], channel);
    return n;
}

const Message* chat_shown(const Chat* chat) {
    size_t n = 0;
    for(size_t i = 0; i < chat->count; i++)
        if(matches(chat->messages[i], chat->view) && n++ == chat->shown) return chat->messages[i];
    return NULL;
}

void chat_open(Chat* chat, const char* channel) {
    strncpy(chat->view, channel, sizeof(chat->view) - 1);
    chat->shown = 0;
    chat->line = 0;
    chat->lines = 0;
}

void chat_drop(Chat* chat) {
    if(!chat->count) return;
    size_t victim = 0, most = 0;
    for(size_t i = chat->count; i-- > 0;) { /* oldest first */
        size_t n = chat_count(chat, chat->messages[i]->channel);
        if(n > most) {
            most = n;
            victim = i;
        }
    }
    if(matches(chat->messages[victim], chat->view)) { /* stay on the message being read */
        size_t position = 0;
        for(size_t i = 0; i < victim; i++)
            position += matches(chat->messages[i], chat->view);
        if(position == chat->shown) chat->line = 0;
        bool last = position + 1 == chat_count(chat, chat->view);
        if(position < chat->shown || (position == chat->shown && last && position)) chat->shown--;
    }
    free(chat->messages[victim]);
    chat->count--;
    memmove(
        &chat->messages[victim],
        &chat->messages[victim + 1],
        sizeof(chat->messages[0]) * (chat->count - victim));
}

void chat_clear(Chat* chat) {
    while(chat->count)
        free(chat->messages[--chat->count]);
}

void chat_add(Chat* chat, const MeshPacket* mesh, int8_t rssi, uint8_t hour, uint8_t minute) {
    for(size_t i = 0; i < chat->count; i++) {
        Message* m = chat->messages[i];
        if(m->id == mesh->id) { /* the same message via another repeater */
            if(m->heard < 255) m->heard++;
            return;
        }
    }
    if(chat->count == CHAT_MAX) chat_drop(chat);

    char text[MESH_TEXT_MAX + 20]; /* spelled-out umlauts take more room */
    mesh_ascii(mesh->text, text, sizeof(text));
    size_t size = strlen(text) + 1;
    Message* m = malloc(sizeof(Message) + size);
    if(!m) return;
    memset(m, 0, sizeof(Message));
    m->id = mesh->id;
    m->hour = hour;
    m->minute = minute;
    m->rssi = rssi;
    m->hops = mesh->hops;
    m->heard = 1;
    memcpy(m->channel, mesh->channel->name, sizeof(m->channel));
    memcpy(m->text, text, size);

    memmove(&chat->messages[1], &chat->messages[0], sizeof(chat->messages[0]) * chat->count);
    chat->messages[0] = m;
    chat->count++;
    /* keep an older message on screen while it is being read */
    if(matches(m, chat->view) && (chat->shown || chat->line)) chat->shown++;
}

void chat_scroll(Chat* chat, bool down, size_t rows) {
    if(down) {
        if(chat->line + rows < chat->lines) {
            chat->line++;
        } else if(chat->shown + 1 < chat_count(chat, chat->view)) {
            chat->shown++;
            chat->line = 0;
        }
    } else if(chat->line) {
        chat->line--;
    } else if(chat->shown) {
        chat->shown--;
    }
}
