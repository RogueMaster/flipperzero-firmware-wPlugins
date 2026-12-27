// SPDX-License-Identifier: GPL-3.0-only
// The node table's emoji names: kept apart, in blocks, and freed as nodes leave.
#include "../src/mt_model.h"

#include <stdio.h>

static int fails;
#define CHECK(c)                                                \
    do {                                                        \
        if(!(c)) {                                              \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            fails++;                                            \
        }                                                       \
    } while(0)

static uint32_t emoji_used(const MtModel* m) {
    uint32_t used = 0;
    for(size_t g = 0; g < MT_EMOJI_GROUPS; g++) {
        if(!m->emoji_groups[g]) continue;
        for(size_t i = 0; i < MT_EMOJI_GROUP; i++)
            used += m->emoji_groups[g][i].num != 0;
    }
    return used;
}

int main(void) {
    MtModel* m = mt_model_alloc();

    // A node without emoji takes no entry; one with them draws them.
    MtNode* a = mt_model_node_upsert(m, 0x1001);
    mt_model_set_emoji(m, a, "", "");
    CHECK(!a->emoji && emoji_used(m) == 0);
    MtNode* b = mt_model_node_upsert(m, 0x1002);
    mt_model_set_emoji(m, b, "\x81\x82", NULL);
    CHECK(b->emoji && emoji_used(m) == 1);
    CHECK(strcmp(mt_model_node_short(m, b), "\x81\x82") == 0);
    CHECK(strcmp(mt_model_node_long(m, b), b->long_name) == 0); // none for the long name
    mt_model_set_emoji(m, b, NULL, "Bo \x81\x82");
    CHECK(strcmp(mt_model_node_short(m, b), "\x81\x82") == 0); // NULL kept the short one
    CHECK(strcmp(mt_model_node_long(m, b), "Bo \x81\x82") == 0);
    // Both gone: the entry is freed.
    mt_model_set_emoji(m, b, "", "");
    CHECK(!b->emoji && emoji_used(m) == 0);
    CHECK(strcmp(mt_model_node_short(m, b), b->short_name) == 0);

    // A full table of nodes with emoji, then as many again: every name is kept while its node
    // is there or waiting to be written, and freed after.
    for(uint32_t i = 0; i < MT_MAX_NODES; i++) {
        MtNode* n = mt_model_node_upsert(m, 0x2000 + i);
        n->last_heard = i + 1;
        mt_model_set_emoji(m, n, "\x81\x83", "");
    }
    CHECK(m->emoji_dropped == 0);
    for(uint32_t i = 0; i < MT_MAX_NODES; i++) {
        MtNode* n = mt_model_node_upsert(m, 0x3000 + i);
        n->last_heard = 1000 + i;
        mt_model_set_emoji(m, n, "\x81\x84", "");
        // the worker writes what waits, as it does a pass
        while(m->evicted_count) {
            uint32_t num = m->evicted[0].num;
            if(m->evicted[0].emoji) CHECK(mt_model_emoji(m, num) != NULL); // still there to write
            memmove(&m->evicted[0], &m->evicted[1], sizeof(MtNode) * (MT_MAX_EVICTED - 1));
            m->evicted_count--;
            mt_model_emoji_release(m, num);
        }
    }
    CHECK(m->emoji_dropped == 0);
    CHECK(emoji_used(m) == m->node_count - 0); // all in the table, none left over
    for(uint16_t i = 0; i < m->node_count; i++) {
        MtNode* n = mt_model_node(m, i);
        CHECK(n->emoji == (mt_model_emoji(m, n->num) != NULL));
    }

    // A node evicted and back before it was written keeps its names.
    MtNode* c = mt_model_node_find(m, 0x3000);
    c->last_heard = 0; // the oldest: the next to go
    MtNode* d = mt_model_node_upsert(m, 0x4000);
    d->last_heard = 5000;
    CHECK(m->evicted_count == 1 && m->evicted[0].num == 0x3000);
    MtNode* back = NULL;
    // the oldest now is 0x3001; bring 0x3000 back over it
    mt_model_node_find(m, 0x3001)->last_heard = 0;
    back = mt_model_node_upsert(m, 0x3000);
    CHECK(back->emoji);
    mt_model_emoji_release(m, 0x3000); // its old copy written: it is back, so the names stay
    CHECK(mt_model_emoji(m, 0x3000) != NULL);
    CHECK(strcmp(mt_model_node_short(m, back), "\x81\x84") == 0);

    // Evicted ones that overflow the waiting list (never written) are freed too.
    for(uint32_t i = 0; i < 3 * MT_MAX_EVICTED; i++) {
        uint16_t oldest = 0;
        for(uint16_t k = 1; k < m->node_count; k++) {
            if(mt_model_node(m, k)->last_heard < mt_model_node(m, oldest)->last_heard) oldest = k;
        }
        MtNode* n = mt_model_node_upsert(m, 0x5000 + i);
        n->last_heard = 9000 + i;
        mt_model_set_emoji(m, n, "\x81\x85", "");
    }
    CHECK(m->evicted_count == MT_MAX_EVICTED);
    uint32_t waiting_with = 0;
    for(uint16_t i = 0; i < m->evicted_count; i++)
        waiting_with += m->evicted[i].emoji;
    CHECK(emoji_used(m) <= m->node_count + waiting_with);
    CHECK(m->emoji_dropped == 0);

    mt_model_free(m);
    if(fails) return 1;
    printf("test_model: ok\n");
    return 0;
}
