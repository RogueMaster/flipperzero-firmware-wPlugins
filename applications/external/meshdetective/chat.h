/* The channel messages kept in memory, and which of them is on screen. Plain C. */
#pragma once

#include "mesh.h"

#define CHAT_MAX 100

typedef struct {
    uint32_t id;
    uint8_t hour, minute;
    int8_t rssi;
    uint8_t hops;
    uint8_t heard; /* copies received, including repeats */
    char channel[MESH_CHANNEL_MAX];
    char text[]; /* ready for the screen */
} Message;

typedef struct {
    Message* messages[CHAT_MAX]; /* newest first */
    size_t count;
    char view[MESH_CHANNEL_MAX]; /* channel shown; empty shows all of them */
    size_t shown; /* message on screen, counted within the view */
    size_t line, lines; /* first line on screen and number of lines of that message */
} Chat;

/* Add a message, or count it when it was heard before. If the list is full, one is dropped. */
void chat_add(Chat* chat, const MeshPacket* mesh, int8_t rssi, uint8_t hour, uint8_t minute);
/* Drop the oldest message of the channel that has the most, so that quiet channels keep theirs. */
void chat_drop(Chat* chat);
void chat_clear(Chat* chat);

/* Switch to a channel, or to all of them with "". Starts at the newest message. */
void chat_open(Chat* chat, const char* channel);
/* Messages kept for a channel, or in total with "". */
size_t chat_count(const Chat* chat, const char* channel);
/* The message on screen, or NULL when the view is empty. */
const Message* chat_shown(const Chat* chat);
/* Scroll by a line, and on to the next message at the end; rows is what fits on screen. */
void chat_scroll(Chat* chat, bool down, size_t rows);
