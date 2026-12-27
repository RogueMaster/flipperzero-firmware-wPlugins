// Channel sets: what a Meshtastic channel link (https://meshtastic.org/e/#...) carries,
// and what has to be written to a radio to join one. Pure C with no Flipper dependencies,
// so it can be unit-tested on a host.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_link.h"

#define MT_CHANNEL_SLOTS        8 // a radio has this many
#define MT_CHANNEL_SETTINGS_LEN 76 // an encoded ChannelSettings at its largest, and a little
#define MT_CHANNEL_LORA_LEN     96 // the same for a LoRaConfig
#define MT_CHANNEL_SET_LEN \
    (MT_CHANNEL_SLOTS * (MT_CHANNEL_SETTINGS_LEN + 2) + MT_CHANNEL_LORA_LEN + 2)
#define MT_CHANNEL_SET_NAME_LEN 12 // 11 characters + NUL, as in ChannelSettings.name

// Channel.Role
#define MT_CHANNEL_DISABLED  0
#define MT_CHANNEL_PRIMARY   1
#define MT_CHANNEL_SECONDARY 2

// One channel's settings (its name and key among them), encoded as the radio gave them
// or as a link carried them: kept whole, so nothing in them is lost on the way.
typedef struct {
    uint8_t len;
    uint8_t bytes[MT_CHANNEL_SETTINGS_LEN];
} MtChannelSettings;

typedef struct {
    uint8_t count; // the first is the set's primary channel
    MtChannelSettings channels[MT_CHANNEL_SLOTS];
    uint8_t lora_len; // 0: the set says nothing about the radio's LoRa settings
    uint8_t lora[MT_CHANNEL_LORA_LEN];
    bool add; // the link asks for its channels to be added, not to replace the radio's
} MtChannelSet;

// A channel's name as the screen can show it: printable ASCII; "" for the unnamed
// (default) one or a name with nothing drawable.
void mt_channel_settings_name(const MtChannelSettings* settings, char* dst, size_t dst_size);
// Whether two are the same channel: the same name and the same key.
bool mt_channel_settings_same(const MtChannelSettings* a, const MtChannelSettings* b);

// A ChannelSet's bytes to a set; false when they are not one, or it has no channel.
bool mt_channel_set_decode(const uint8_t* raw, size_t raw_len, MtChannelSet* set);
// And back. Returns the length, or 0 when it does not fit in raw_size.
size_t mt_channel_set_encode(const MtChannelSet* set, uint8_t* raw, size_t raw_size);

// From a channel link, and from a tag holding one. (MtLinkBad also for a channel link
// whose data is not a channel set.)
MtLinkResult mt_channel_set_from_url(const char* url, MtChannelSet* set);
MtLinkResult mt_channel_set_from_tag(const uint8_t* data, size_t size, MtChannelSet* set);

// What to write to the radio.
typedef struct {
    uint8_t index;
    uint8_t role;
    MtChannelSettings settings; // len 0 with MT_CHANNEL_DISABLED
} MtChannelWrite;

typedef struct {
    uint8_t count;
    MtChannelWrite writes[MT_CHANNEL_SLOTS];
    uint8_t lora_len; // 0: the LoRa settings stay
    uint8_t lora[MT_CHANNEL_LORA_LEN];
    // for the screen
    uint8_t added; // channels that get a slot
    uint8_t already; // channels of the set the radio has
    uint8_t no_room; // channels of the set there is no free slot for
} MtChannelPlan;

// Joining: each channel of the set the radio does not have goes in a free slot, as a
// secondary channel (as the primary when the radio has none). Nothing the radio has is
// touched, and neither are its LoRa settings.
void mt_channel_plan_add(
    MtChannelPlan* plan,
    const MtChannelSet* set,
    const uint8_t roles[MT_CHANNEL_SLOTS],
    const MtChannelSettings current[MT_CHANNEL_SLOTS]);

// Replacing: the set's channels become the radio's, in the set's order, the other slots
// are disabled, and the set's LoRa settings (when it has any) become the radio's.
void mt_channel_plan_replace(MtChannelPlan* plan, const MtChannelSet* set);
