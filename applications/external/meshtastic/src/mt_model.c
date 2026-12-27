// SPDX-License-Identifier: GPL-3.0-only
#include "mt_model.h"

#include <furi_hal_rtc.h>

MtModel* mt_model_alloc(void) {
    MtModel* model = malloc(sizeof(MtModel));
    memset(model, 0, sizeof(MtModel));
    model->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    model->link = MtLinkNoRadio;
    model->hop_limit = 3;
    snprintf(model->canned, sizeof(model->canned), "Hi|Bye|Yes|No|Ok");
    return model;
}

void mt_model_free(MtModel* model) {
    furi_check(model);
    for(uint16_t i = 0; i < MT_MAX_MESSAGES; i++)
        free(model->messages[i]);
    for(uint16_t i = 0; i < MT_MAX_NODES / MT_NODE_GROUP; i++)
        free(model->node_groups[i]);
    for(uint16_t i = 0; i < MT_EMOJI_GROUPS; i++)
        free(model->emoji_groups[i]);
    furi_mutex_free(model->mutex);
    free(model);
}

void mt_model_lock(MtModel* model) {
    furi_check(furi_mutex_acquire(model->mutex, FuriWaitForever) == FuriStatusOk);
}

void mt_model_unlock(MtModel* model) {
    furi_check(furi_mutex_release(model->mutex) == FuriStatusOk);
}

MtNode* mt_model_node_find(MtModel* model, uint32_t num) {
    for(uint16_t i = 0; i < model->node_count; i++) {
        MtNode* node = mt_model_node(model, i);
        if(node->num == num) return node;
    }
    return NULL;
}

MtNode* mt_model_my_node(MtModel* model) {
    if(!model->my_node_num) return NULL;
    return mt_model_node_find(model, model->my_node_num);
}

MtNode* mt_model_node_upsert(MtModel* model, uint32_t num) {
    MtNode* node = mt_model_node_find(model, num);
    if(node) return node;

    if(model->node_count < MT_MAX_NODES) {
        MtNode** group = &model->node_groups[model->node_count / MT_NODE_GROUP];
        if(!*group) *group = malloc(sizeof(MtNode) * MT_NODE_GROUP);
        node = mt_model_node(model, model->node_count++);
    } else {
        // Full: reuse the slot of the node heard longest ago, never our own radio nor the
        // node on the node page.
        node = NULL;
        for(uint16_t i = 0; i < model->node_count; i++) {
            MtNode* n = mt_model_node(model, i);
            if(n->num == model->my_node_num || n->num == model->pinned_num) continue;
            if(!node || n->last_heard < node->last_heard) node = n;
        }
        furi_check(node);
        // to the node store, when there is room to wait (the oldest waiting goes first)
        if(model->evicted_count == MT_MAX_EVICTED) {
            uint32_t dropped = model->evicted[0].num; // never written: its emoji names go
            memmove(&model->evicted[0], &model->evicted[1], sizeof(MtNode) * (MT_MAX_EVICTED - 1));
            model->evicted_count--;
            mt_model_emoji_release(model, dropped);
        }
        model->evicted[model->evicted_count++] = *node;
    }
    memset(node, 0, sizeof(MtNode));
    node->num = num;
    node->emoji = mt_model_emoji(model, num) != NULL; // back before it was written
    node->restore = true; // the node store may know it
    model->restore_pending = true;
    node->hops_away = -1;
    snprintf(node->short_name, sizeof(node->short_name), "%04lx", num & 0xFFFF);
    snprintf(node->long_name, sizeof(node->long_name), "!%08lx", num);
    return node;
}

MtMessage* mt_model_message_add(MtModel* model, const char* text) {
    uint16_t slot;
    if(model->message_count < MT_MAX_MESSAGES) {
        slot = (model->message_head + model->message_count++) % MT_MAX_MESSAGES;
    } else {
        slot = model->message_head;
        model->message_head = (model->message_head + 1) % MT_MAX_MESSAGES;
    }
    // A block as long as the text: most are far shorter than the most there may be.
    // (strnlen is not among what the firmware gives apps.)
    size_t len = 0;
    while(len < MT_MESSAGE_LEN - 1 && text[len])
        len++;
    free(model->messages[slot]);
    MtMessage* message = malloc(sizeof(MtMessage) + len + 1);
    memset(message, 0, sizeof(MtMessage));
    memcpy(message->text, text, len);
    message->text[len] = '\0';
    model->messages[slot] = message;
    message->seq = ++model->message_seq;
    return message;
}

MtMessage* mt_model_message_at(MtModel* model, uint16_t i) {
    if(i >= model->message_count) return NULL;
    uint16_t slot = (model->message_head + model->message_count - 1 - i) % MT_MAX_MESSAGES;
    return model->messages[slot];
}

int32_t mt_model_message_index(MtModel* model, uint32_t seq) {
    // Seqs are consecutive in the ring, so the place follows from the newest one's.
    if(!seq || seq > model->message_seq) return -1;
    uint32_t i = model->message_seq - seq;
    return i < model->message_count ? (int32_t)i : -1;
}

void mt_model_channel_name(MtModel* model, uint8_t index, char* dst, size_t dst_size) {
    if(index < MT_MAX_CHANNELS && model->channels[index][0]) {
        snprintf(dst, dst_size, "%s", model->channels[index]);
    } else if(index == 0) {
        snprintf(dst, dst_size, "Primary");
    } else {
        snprintf(dst, dst_size, "Ch %u", index);
    }
}

uint32_t mt_model_now(MtModel* model) {
    uint32_t now = furi_hal_rtc_get_timestamp();
    for(uint16_t i = 0; i < model->node_count; i++) {
        uint32_t heard = mt_model_node(model, i)->last_heard;
        if(heard > now) now = heard;
    }
    return now;
}

static bool mt_model_before(const MtModel* model, const MtNode* a, const MtNode* b) {
    if((a->num == model->my_node_num) != (b->num == model->my_node_num)) {
        return a->num == model->my_node_num;
    }
    // By the minute: on a busy mesh every packet would reshuffle the list otherwise.
    if(a->last_heard / 60 != b->last_heard / 60) return a->last_heard > b->last_heard;
    return a->num < b->num;
}

uint16_t mt_model_sorted(MtModel* model, uint8_t* order) {
    // Insertion sort: 80 nodes at most, and nearly in order from one draw to the next.
    for(uint16_t i = 0; i < model->node_count; i++) {
        uint16_t j = i;
        while(j > 0 && mt_model_before(
                           model, mt_model_node(model, i), mt_model_node(model, order[j - 1]))) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = (uint8_t)i;
    }
    return model->node_count;
}

uint16_t mt_model_unread(MtModel* model) {
    uint16_t unread = 0;
    for(uint16_t i = 0; i < model->message_count; i++) {
        const MtMessage* message = mt_model_message_at(model, i);
        if(message->seq <= model->read_seq) break;
        if(message->status == MtMessageReceived) unread++;
    }
    return unread;
}

bool mt_model_is_friend(const MtModel* model, uint32_t num) {
    for(uint8_t i = 0; i < model->friend_count; i++) {
        if(model->friends[i] == num) return true;
    }
    return false;
}

bool mt_model_set_friend(MtModel* model, uint32_t num, bool friend) {
    for(uint8_t i = 0; i < model->friend_count; i++) {
        if(model->friends[i] != num) continue;
        if(!friend) model->friends[i] = model->friends[--model->friend_count];
        return true;
    }
    if(!friend) return true;
    if(model->friend_count >= MT_MAX_FRIENDS) return false;
    model->friends[model->friend_count++] = num;
    return true;
}

const MtEmojiNames* mt_model_emoji(const MtModel* model, uint32_t num) {
    if(!num) return NULL;
    for(size_t g = 0; g < MT_EMOJI_GROUPS; g++) {
        const MtEmojiNames* group = model->emoji_groups[g];
        if(!group) continue;
        for(size_t i = 0; i < MT_EMOJI_GROUP; i++) {
            if(group[i].num == num) return &group[i];
        }
    }
    return NULL;
}

// A free entry, in a new block when the others are full; NULL when there is no room.
static MtEmojiNames* mt_model_emoji_free_entry(MtModel* model) {
    for(size_t g = 0; g < MT_EMOJI_GROUPS; g++) {
        MtEmojiNames* group = model->emoji_groups[g];
        if(!group) continue;
        for(size_t i = 0; i < MT_EMOJI_GROUP; i++) {
            if(!group[i].num) return &group[i];
        }
    }
    for(size_t g = 0; g < MT_EMOJI_GROUPS; g++) {
        if(!model->emoji_groups[g]) {
            model->emoji_groups[g] = malloc(sizeof(MtEmojiNames) * MT_EMOJI_GROUP);
            memset(model->emoji_groups[g], 0, sizeof(MtEmojiNames) * MT_EMOJI_GROUP);
            return &model->emoji_groups[g][0];
        }
    }
    return NULL;
}

static void mt_model_emoji_copy(char* dst, size_t size, const char* src) {
    strncpy(dst, src, size - 1);
    dst[size - 1] = '\0';
}

void mt_model_set_emoji(
    MtModel* model,
    MtNode* node,
    const char* short_emoji,
    const char* long_emoji) {
    MtEmojiNames* e = (MtEmojiNames*)mt_model_emoji(model, node->num);
    bool any = (short_emoji && short_emoji[0]) || (long_emoji && long_emoji[0]) ||
               (e && ((!short_emoji && e->short_emoji[0]) || (!long_emoji && e->long_emoji[0])));
    if(!any) {
        if(e) memset(e, 0, sizeof(*e));
        node->emoji = false;
        return;
    }
    if(!e) {
        e = mt_model_emoji_free_entry(model);
        if(!e) {
            model->emoji_dropped++; // (cannot happen: there is room for every node)
            node->emoji = false;
            return;
        }
        e->num = node->num;
    }
    if(short_emoji) mt_model_emoji_copy(e->short_emoji, sizeof(e->short_emoji), short_emoji);
    if(long_emoji) mt_model_emoji_copy(e->long_emoji, sizeof(e->long_emoji), long_emoji);
    node->emoji = true;
}

void mt_model_emoji_release(MtModel* model, uint32_t num) {
    if(mt_model_node_find(model, num)) return; // back in the table
    MtEmojiNames* e = (MtEmojiNames*)mt_model_emoji(model, num);
    if(e) memset(e, 0, sizeof(*e));
}
