// Host test for mt_channels. Built by run_tests.sh.
// SPDX-License-Identifier: GPL-3.0-only
#include "../src/mt_channels.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ChannelSets made with the Python protobufs.
// The default primary (key 01, no name), "Hax" (16-byte key 20..2f), "Summit Crew"
// (32-byte key 40..5f, uplink on), and LoRa: preset LONG_FAST, region US, 3 hops, tx on.
#define THREE \
    "CgMSAQEKFxIQICEiIyQlJicoKSorLC0uLxoDSGF4CjESIEBBQkNERUZHSElKS0xNTk9QUVJTVFVWV1hZWltcXV5fGgtTdW1taXQgQ3JldygBEggIATgBQANIAQ"
// "Trail" alone (16-byte key 70..7f), no LoRa settings.
#define TRAIL "ChkSEHBxcnN0dXZ3eHl6e3x9fn8aBVRyYWls"

static void name_is(const MtChannelSettings* settings, const char* want) {
    char name[MT_CHANNEL_SET_NAME_LEN];
    mt_channel_settings_name(settings, name, sizeof(name));
    if(strcmp(name, want) != 0) {
        printf("name \"%s\", want \"%s\"\n", name, want);
        assert(0);
    }
}

int main(void) {
    MtChannelSet* set = malloc(sizeof(MtChannelSet));
    MtChannelSet* trail = malloc(sizeof(MtChannelSet));
    MtChannelPlan* plan = malloc(sizeof(MtChannelPlan));

    assert(mt_channel_set_from_url("https://meshtastic.org/e/#" THREE, set) == MtLinkOk);
    assert(set->count == 3 && !set->add && set->lora_len == 8);
    name_is(&set->channels[0], "");
    name_is(&set->channels[1], "Hax");
    name_is(&set->channels[2], "Summit Crew");
    assert(set->channels[0].len == 3 && set->channels[2].len == 49);

    assert(
        mt_channel_set_from_url("https://meshtastic.org/e/?add=true#" TRAIL, trail) == MtLinkOk);
    assert(trail->count == 1 && trail->add && trail->lora_len == 0);
    name_is(&trail->channels[0], "Trail");
    assert(
        mt_channel_set_from_url("HTTPS://www.Meshtastic.org/e?ADD=TRUE#" TRAIL, trail) ==
        MtLinkOk);
    assert(trail->add);
    assert(mt_channel_set_from_url("meshtastic://meshtastic.org/e/#" TRAIL, trail) == MtLinkOk);
    assert(!trail->add);

    // not channel links, and channel links with nothing usable
    assert(mt_channel_set_from_url("https://meshtastic.org/v/#" TRAIL, trail) == MtLinkOther);
    assert(mt_channel_set_from_url("https://example.org/e/#" TRAIL, trail) == MtLinkOther);
    assert(mt_channel_set_from_url("https://meshtastic.org/e/", trail) == MtLinkBad);
    assert(mt_channel_set_from_url("https://meshtastic.org/e/#", trail) == MtLinkBad);
    assert(
        mt_channel_set_from_url("https://meshtastic.org/e/#EggIATgBQANIAQ", trail) ==
        MtLinkBad); // LoRa only
    assert(
        mt_channel_set_from_url("https://meshtastic.org/e/#ChkSEHBx", trail) ==
        MtLinkBad); // cut short
    assert(mt_channel_set_from_url("https://meshtastic.org/e/#" TRAIL, trail) == MtLinkOk);

    // out again and back: the same bytes, through a tag too
    uint8_t raw[MT_CHANNEL_SET_LEN];
    char url[1100];
    uint8_t tag[1200];
    size_t raw_len = mt_channel_set_encode(set, raw, sizeof(raw));
    assert(raw_len == 91);
    assert(mt_channel_set_encode(set, raw, 90) == 0);
    assert(mt_link_make(MtLinkChannels, false, raw, raw_len, url, sizeof(url)));
    assert(strcmp(url, "https://meshtastic.org/e/#" THREE) == 0);
    size_t tag_len = mt_link_tag_data(url, tag, sizeof(tag));
    assert(tag_len);
    MtChannelSet* back = malloc(sizeof(MtChannelSet));
    assert(mt_channel_set_from_tag(tag, tag_len, back) == MtLinkOk);
    assert(back->count == 3 && back->lora_len == 8 && !back->add);
    assert(mt_channel_settings_same(&back->channels[2], &set->channels[2]));
    assert(mt_link_make(MtLinkChannels, true, raw, raw_len, url, sizeof(url)));
    tag_len = mt_link_tag_data(url, tag, sizeof(tag));
    assert(mt_channel_set_from_tag(tag, tag_len, back) == MtLinkOk && back->add);
    // a contact tag is not a channel tag
    assert(mt_link_make(MtLinkContact, false, raw, raw_len, url, sizeof(url)));
    tag_len = mt_link_tag_data(url, tag, sizeof(tag));
    assert(mt_channel_set_from_tag(tag, tag_len, back) == MtLinkOther);
    // eight channels at their largest still make a link and a tag (a big one)
    MtChannelSet* big = malloc(sizeof(MtChannelSet));
    memset(big, 0, sizeof(*big));
    big->count = MT_CHANNEL_SLOTS;
    for(uint8_t i = 0; i < MT_CHANNEL_SLOTS; i++)
        big->channels[i] = set->channels[2];
    big->lora_len = set->lora_len;
    memcpy(big->lora, set->lora, set->lora_len);
    raw_len = mt_channel_set_encode(big, raw, sizeof(raw));
    assert(raw_len && mt_link_make(MtLinkChannels, false, raw, raw_len, url, sizeof(url)));
    tag_len = mt_link_tag_data(url, tag, sizeof(tag));
    assert(
        tag_len > 504 &&
        mt_channel_set_from_tag(tag, tag_len, back) == MtLinkOk); // not an NTAG215's worth
    assert(back->count == MT_CHANNEL_SLOTS);

    // same channel: name and key
    assert(mt_channel_settings_same(&set->channels[1], &set->channels[1]));
    assert(!mt_channel_settings_same(&set->channels[1], &set->channels[2]));
    MtChannelSettings rekeyed = set->channels[1];
    rekeyed.bytes[5] ^= 1; // a byte of the key
    assert(!mt_channel_settings_same(&set->channels[1], &rekeyed));

    // joining: a radio with the default primary and Hax gets only what it lacks
    uint8_t roles[MT_CHANNEL_SLOTS] = {MT_CHANNEL_PRIMARY, MT_CHANNEL_SECONDARY};
    MtChannelSettings current[MT_CHANNEL_SLOTS];
    memset(current, 0, sizeof(current));
    current[0] = set->channels[0];
    current[1] = set->channels[1];
    mt_channel_plan_add(plan, set, roles, current);
    assert(plan->count == 1 && plan->added == 1 && plan->already == 2 && plan->no_room == 0);
    assert(plan->writes[0].index == 2 && plan->writes[0].role == MT_CHANNEL_SECONDARY);
    assert(mt_channel_settings_same(&plan->writes[0].settings, &set->channels[2]));
    assert(plan->lora_len == 0); // joining never touches the LoRa settings

    // a slot that was disabled in between is the one used
    roles[2] = MT_CHANNEL_SECONDARY;
    current[2] = trail->channels[0];
    roles[1] = MT_CHANNEL_DISABLED;
    mt_channel_plan_add(plan, set, roles, current); // Hax is "there" only in a disabled slot
    assert(plan->count == 2 && plan->already == 1);
    assert(plan->writes[0].index == 1 && plan->writes[1].index == 3);

    // a full radio takes nothing; a radio with no channels makes the first its primary
    for(uint8_t i = 0; i < MT_CHANNEL_SLOTS; i++) {
        roles[i] = i ? MT_CHANNEL_SECONDARY : MT_CHANNEL_PRIMARY;
        current[i] = trail->channels[0];
    }
    mt_channel_plan_add(plan, set, roles, current);
    assert(plan->count == 0 && plan->no_room == 3);
    memset(roles, 0, sizeof(roles));
    mt_channel_plan_add(plan, set, roles, current);
    assert(
        plan->count == 3 && plan->writes[0].index == 0 &&
        plan->writes[0].role == MT_CHANNEL_PRIMARY);
    assert(plan->writes[1].role == MT_CHANNEL_SECONDARY);
    // the same channel twice in a set is one channel
    back->count = 2;
    back->channels[0] = back->channels[1] = trail->channels[0];
    mt_channel_plan_add(plan, back, roles, current);
    assert(plan->count == 1 && plan->already == 1);

    // replacing: every slot is written, and the LoRa settings go along
    mt_channel_plan_replace(plan, set);
    assert(plan->count == MT_CHANNEL_SLOTS && plan->added == 3 && plan->lora_len == 8);
    assert(
        plan->writes[0].role == MT_CHANNEL_PRIMARY &&
        plan->writes[2].role == MT_CHANNEL_SECONDARY);
    assert(plan->writes[3].role == MT_CHANNEL_DISABLED && plan->writes[3].settings.len == 0);
    assert(plan->writes[7].index == 7);

    // junk does no harm
    for(int b = 0; b < 256; b++) {
        memset(raw, b, sizeof(raw));
        mt_channel_set_decode(raw, sizeof(raw), back);
        assert(back->count <= MT_CHANNEL_SLOTS);
    }

    free(big);
    free(back);
    free(plan);
    free(trail);
    free(set);
    printf("test_channels: ok\n");
    return 0;
}
