// SPDX-License-Identifier: GPL-3.0-only
#include "mt_channels.h"
#include "mt_text.h"

#include <stdlib.h>
#include <string.h>

// ChannelSettings: psk = 2, name = 3.
static void mt_channel_settings_parts(
    const MtChannelSettings* settings,
    MtPbReader* psk,
    MtPbReader* name) {
    MtPbReader r = {settings->bytes, settings->bytes + settings->len};
    MtPbReader bytes;
    uint32_t number;
    uint8_t wire;
    uint64_t value;
    psk->p = psk->end = name->p = name->end = settings->bytes;
    while(r.p < r.end && mt_pb_read_field(&r, &number, &wire, &value, &bytes)) {
        if(number == 2 && wire == 2) *psk = bytes;
        if(number == 3 && wire == 2) *name = bytes;
    }
}

void mt_channel_settings_name(const MtChannelSettings* settings, char* dst, size_t dst_size) {
    MtPbReader psk, name;
    char text[32];
    mt_channel_settings_parts(settings, &psk, &name);
    size_t len = (size_t)(name.end - name.p);
    if(len > sizeof(text) - 1) len = sizeof(text) - 1;
    memcpy(text, name.p, len);
    text[len] = '\0';
    mt_text_ascii(dst, dst_size, text);
}

bool mt_channel_settings_same(const MtChannelSettings* a, const MtChannelSettings* b) {
    MtPbReader psk_a, name_a, psk_b, name_b;
    mt_channel_settings_parts(a, &psk_a, &name_a);
    mt_channel_settings_parts(b, &psk_b, &name_b);
    size_t psk_len = (size_t)(psk_a.end - psk_a.p);
    size_t name_len = (size_t)(name_a.end - name_a.p);
    return psk_len == (size_t)(psk_b.end - psk_b.p) &&
           name_len == (size_t)(name_b.end - name_b.p) && memcmp(psk_a.p, psk_b.p, psk_len) == 0 &&
           memcmp(name_a.p, name_b.p, name_len) == 0;
}

// ChannelSet: settings = 1 (repeated), lora_config = 2.
bool mt_channel_set_decode(const uint8_t* raw, size_t raw_len, MtChannelSet* set) {
    MtPbReader r = {raw, raw + raw_len};
    MtPbReader bytes;
    uint32_t number;
    uint8_t wire;
    uint64_t value;
    set->count = 0;
    set->lora_len = 0;
    while(r.p < r.end) {
        if(!mt_pb_read_field(&r, &number, &wire, &value, &bytes)) return false;
        if(wire != 2) continue;
        size_t len = (size_t)(bytes.end - bytes.p);
        if(number == 1) {
            if(set->count >= MT_CHANNEL_SLOTS || len > MT_CHANNEL_SETTINGS_LEN) return false;
            // What is in it has to be a message too, or it is some other data.
            MtPbReader inner = bytes;
            MtPbReader ignored;
            while(inner.p < inner.end) {
                if(!mt_pb_read_field(&inner, &number, &wire, &value, &ignored)) return false;
            }
            MtChannelSettings* channel = &set->channels[set->count++];
            channel->len = (uint8_t)len;
            memcpy(channel->bytes, bytes.p, len);
        } else if(number == 2) {
            if(len > MT_CHANNEL_LORA_LEN) return false;
            set->lora_len = (uint8_t)len;
            memcpy(set->lora, bytes.p, len);
        }
    }
    return set->count > 0;
}

size_t mt_channel_set_encode(const MtChannelSet* set, uint8_t* raw, size_t raw_size) {
    size_t n = 0;
    for(uint8_t i = 0; i < set->count; i++) {
        const MtChannelSettings* channel = &set->channels[i];
        if(n + 3 + channel->len > raw_size) return 0;
        n += mt_pb_put_key(raw + n, 1, 2, channel->len);
        memcpy(raw + n, channel->bytes, channel->len);
        n += channel->len;
    }
    if(set->lora_len) {
        if(n + 3 + set->lora_len > raw_size) return 0;
        n += mt_pb_put_key(raw + n, 2, 2, set->lora_len);
        memcpy(raw + n, set->lora, set->lora_len);
        n += set->lora_len;
    }
    return n;
}

static MtLinkResult mt_channel_set_finish(
    MtLinkResult link,
    const uint8_t* raw,
    size_t raw_len,
    MtChannelSet* set) {
    if(link != MtLinkOk) return link;
    return mt_channel_set_decode(raw, raw_len, set) ? MtLinkOk : MtLinkBad;
}

MtLinkResult mt_channel_set_from_url(const char* url, MtChannelSet* set) {
    uint8_t* raw = malloc(MT_CHANNEL_SET_LEN);
    size_t raw_len = 0;
    set->add = false;
    MtLinkResult link =
        mt_link_from_url(url, MtLinkChannels, raw, MT_CHANNEL_SET_LEN, &raw_len, &set->add);
    link = mt_channel_set_finish(link, raw, raw_len, set);
    free(raw);
    return link;
}

MtLinkResult mt_channel_set_from_tag(const uint8_t* data, size_t size, MtChannelSet* set) {
    uint8_t* raw = malloc(MT_CHANNEL_SET_LEN);
    size_t raw_len = 0;
    set->add = false;
    MtLinkResult link =
        mt_link_from_tag(data, size, MtLinkChannels, raw, MT_CHANNEL_SET_LEN, &raw_len, &set->add);
    link = mt_channel_set_finish(link, raw, raw_len, set);
    free(raw);
    return link;
}

void mt_channel_plan_add(
    MtChannelPlan* plan,
    const MtChannelSet* set,
    const uint8_t roles[MT_CHANNEL_SLOTS],
    const MtChannelSettings current[MT_CHANNEL_SLOTS]) {
    bool taken[MT_CHANNEL_SLOTS];
    memset(plan, 0, sizeof(*plan));
    for(uint8_t slot = 0; slot < MT_CHANNEL_SLOTS; slot++) {
        taken[slot] = roles[slot] != MT_CHANNEL_DISABLED;
    }
    for(uint8_t i = 0; i < set->count; i++) {
        const MtChannelSettings* channel = &set->channels[i];
        bool have = false;
        for(uint8_t slot = 0; slot < MT_CHANNEL_SLOTS && !have; slot++) {
            have = roles[slot] != MT_CHANNEL_DISABLED &&
                   mt_channel_settings_same(channel, &current[slot]);
        }
        // Twice in the set is once on the radio.
        for(uint8_t w = 0; w < plan->count && !have; w++) {
            have = mt_channel_settings_same(channel, &plan->writes[w].settings);
        }
        if(have) {
            plan->already++;
            continue;
        }
        uint8_t slot = 0;
        while(slot < MT_CHANNEL_SLOTS && taken[slot])
            slot++;
        if(slot == MT_CHANNEL_SLOTS) {
            plan->no_room++;
            continue;
        }
        taken[slot] = true;
        MtChannelWrite* write = &plan->writes[plan->count++];
        write->index = slot;
        write->role = slot == 0 ? MT_CHANNEL_PRIMARY : MT_CHANNEL_SECONDARY;
        write->settings = *channel;
        plan->added++;
    }
}

void mt_channel_plan_replace(MtChannelPlan* plan, const MtChannelSet* set) {
    memset(plan, 0, sizeof(*plan));
    for(uint8_t slot = 0; slot < MT_CHANNEL_SLOTS; slot++) {
        MtChannelWrite* write = &plan->writes[plan->count++];
        write->index = slot;
        if(slot < set->count) {
            write->role = slot == 0 ? MT_CHANNEL_PRIMARY : MT_CHANNEL_SECONDARY;
            write->settings = set->channels[slot];
            plan->added++;
        } else {
            write->role = MT_CHANNEL_DISABLED;
        }
    }
    plan->lora_len = set->lora_len;
    memcpy(plan->lora, set->lora, set->lora_len);
}
