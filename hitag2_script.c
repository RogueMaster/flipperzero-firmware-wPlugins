#include "hitag2_script.h"

#include <string.h>

#define PERIOD_T0  (HT2_T0_US - 1)
#define PERIOD_GAP (8 * HT2_T0_US - 1)

#define COMMAND_START_AUTH    (0x18)
#define COMMAND_READ          (0x300)
#define COMMAND_READ_INVERTED (0x110)

static void script_carrier(Hitag2Script* script, size_t periods) {
    memset(&script->period[script->size], PERIOD_T0, periods);
    script->size += periods;
}

static void script_gap(Hitag2Script* script) {
    script->period[script->size - 1] = PERIOD_GAP;
}

/** @return where the wait for the reply starts */
static uint16_t script_command(Hitag2Script* script, uint32_t command, size_t bits) {
    for(uint32_t mask = 1UL << (bits - 1); mask; mask >>= 1) {
        script_gap(script);
        script_carrier(script, command & mask ? HT2_BIT1 : HT2_BIT0);
    }
    script_gap(script);
    const uint16_t reply_at = script->size;
    script_carrier(script, HT2_REPLY_WAIT);
    return reply_at;
}

void hitag2_script_build(Hitag2Script* script) {
    script->size = 0;
    script_carrier(script, 1); // becomes the first gap
    script_command(script, COMMAND_START_AUTH, 5);
    script_command(script, PAXTON_PASSWORD, 32);
    script->pages_at = script->size - 1; // the first gap
    for(uint32_t page = 0; page < PAXTON_PAGES; page++) {
        const uint32_t address = page << 5 | (page ^ 7);
        script->reply_at[HT2_REPLY_PAGE(page)] =
            script_command(script, COMMAND_READ | address, 10);
        script->reply_at[HT2_REPLY_INVERTED(page)] =
            script_command(script, COMMAND_READ_INVERTED | address, 10);
    }
    script_carrier(script, HT2_IDLE);
}

void hitag2_script_sort(const Hitag2Script* script, Hitag2Round* round, const Hitag2Edge* edge) {
    if(edge->position >= script->size - HT2_IDLE) {
        if(edge->position < script->size) round->idle_edges++;
        return;
    }

    // An edge outside every reply is one of our own gaps, or belongs to the login
    for(size_t i = 0; i < HT2_REPLIES; i++) {
        const uint16_t start = script->reply_at[i];
        if(edge->position < start || edge->position >= start + HT2_REPLY_WAIT) continue;

        // The position places the first edge, the timer places the rest
        uint32_t* origin = &round->reply_origin[i];
        if(!*origin) *origin = edge->time_us - (edge->position - start) * HT2_T0_US;
        ht2_reply_add(&round->reply[i], edge->time_us - *origin, edge->rise);
        return;
    }
}
