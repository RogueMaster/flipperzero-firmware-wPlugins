// Everything the UI shows, kept small: decoded protobufs are copied into these structs and dropped.
// The protocol worker writes, the UI reads; both hold the mutex while they touch it.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_channels.h"
#include "mt_store.h"

#include <furi.h>

#define MT_MAX_NODES      64 // the most recently heard; a Flipper has little memory
#define MT_NODE_GROUP     16 // nodes allocated together (MtModel.node_groups)
#define MT_SHORT_NAME_LEN 5 // 4 characters + NUL, as in meshtastic_User.short_name
#define MT_LONG_NAME_LEN  25 // 24 bytes + NUL: what firmware keeps of a long name

#define MT_MAX_MESSAGES        24 // the newest are kept
#define MT_MESSAGE_REACTIONS   6 // different emoji shown on one message
#define MT_MESSAGE_LEN         201 // a text is at most 200 bytes on the air
#define MT_MAX_CHANNELS        8
#define MT_CHANNEL_NAME_LEN    12
#define MT_BROADCAST           0xFFFFFFFFu
#define MT_MAX_FRIENDS         16
#define MT_MAX_EVICTED         4
// Not heard straight for this long, a friend is away: heard straight again, they are near.
#define MT_FRIEND_AWAY_SECONDS (30 * 60)
#define MT_RINGTONE_LEN        231 // 230 characters + NUL, as in the radio's RTTTLConfig
#define MT_MY_CONTACT_LEN      128 // 6 for the number, 2 + 115 for a User at its largest

typedef enum {
    MtLinkNoRadio, // nothing that parses as a frame yet
    MtLinkSyncing, // want_config sent, config stream in progress
    MtLinkReady, // config_complete_id matched our nonce
} MtLinkState;

// Which metrics a node has reported (MtNode.metrics): MT_METRIC_*, in mt_store.h.

typedef struct {
    // (The fields go by size, largest first, so none is padded: there are 64 of these.)
    uint32_t num;
    uint32_t last_heard; // epoch seconds, from the radio
    uint32_t last_direct; // epoch seconds it was last heard straight, no hops; 0 = never
    float snr;
    // device metrics
    float voltage;
    float channel_utilization;
    float air_util_tx;
    // where it says it is, in 1e-7 degrees
    int32_t latitude_i;
    int32_t longitude_i;
    // environment metrics
    float temperature;
    float relative_humidity;
    float barometric_pressure;
    // A hash of its User as last applied (names and key): the same one again, as it comes
    // every few minutes, is not worked through again. 0 = none yet.
    uint32_t user_hash;
    // for the node store (mt_store.h): the quarter hours of `day` (the Flipper's local
    // days since 1970) it was heard in; changed since last written; to be looked up there
    uint16_t day;
    uint8_t bins[12];
    bool dirty;
    bool restore;
    // Always drawable and never empty: printable ASCII only, and until the node's User is
    // known (or when it has nothing the fonts can draw) the end of its id and "!id".
    char short_name[MT_SHORT_NAME_LEN];
    char long_name[MT_LONG_NAME_LEN];
    int8_t hops_away; // -1 = unknown
    uint8_t metrics; // the MT_METRIC_ bits of what it has reported
    uint8_t battery_level; // 0-100, 101 = powered
    bool favorite; // a favorite on the radio (its NodeInfo.is_favorite)
    bool has_key; // it has a public key: key_fp is the start of the key's SHA-256
    uint8_t key_fp[3];
    bool has_position;
    // Its names have emoji: their drawable forms are in MtModel.emoji_names, by its number.
    bool emoji;
} MtNode;

// A node's names with their emoji (the pairs mt_text.h describes), for the screens that draw
// them; "" for one that has none, short_name or long_name being all there is to show. Only
// some nodes have any, so they are kept apart, in blocks allocated as they are needed.
typedef struct {
    uint32_t num; // 0 = free
    char short_emoji[MT_SHORT_NAME_LEN];
    char long_emoji[MT_LONG_NAME_LEN];
} MtEmojiNames;

#define MT_EMOJI_GROUP  8 // emoji names allocated together
// Room for every node in the table and every one waiting to be written to the store.
#define MT_EMOJI_GROUPS ((MT_MAX_NODES + MT_MAX_EVICTED + MT_EMOJI_GROUP - 1) / MT_EMOJI_GROUP)

typedef enum {
    MtMessageReceived,
    MtMessageSending, // handed to the radio, no ack yet
    MtMessageDelivered, // acked: by the addressee, or for a channel by a node that relayed it
    MtMessageFailed, // the radio gave up on it
} MtMessageStatus;

typedef struct {
    uint32_t seq; // 1, 2, 3... in the order they came; never reused
    uint32_t id; // its packet id, which an ack of ours or a reaction to it names
    MtMessageStatus status;
    uint32_t from;
    uint32_t to; // MT_BROADCAST for a channel message, else a direct message
    uint32_t rx_time; // epoch seconds
    uint8_t channel;
    // The emoji others put on it (tapbacks): each different one once, as its picture's
    // index + 1, and how many reactions there were in all.
    bool bell; // it had the bell character in it: the sender wants to be noticed
    bool sensor; // a Detection Sensor's alert ("motion detected"), not something typed
    uint16_t reactions[MT_MESSAGE_REACTIONS];
    uint16_t reaction_count;
    // Drawable and never empty: printable ASCII, and emoji as the pairs mt_text.h describes.
    // Each message is a block of its own, as long as its text (at most MT_MESSAGE_LEN - 1).
    char text[];
} MtMessage;

typedef enum {
    MtTraceNone,
    MtTraceWaiting, // asked; the answer has to come back across the mesh
    MtTraceDone,
    MtTraceFailed, // the radio gave up on the request
} MtTraceState;

#define MT_TRACE_HOPS        8
#define MT_TRACE_SNR_UNKNOWN (-128)

// A traceroute, the latest one asked for. The routes hold only the nodes in between;
// each snr list has one more entry than its route, for the node the leg ends at
// (in quarter dB, MT_TRACE_SNR_UNKNOWN when a node did not say).
typedef struct {
    MtTraceState state;
    uint32_t to;
    uint32_t id; // the request's packet id, which the answer names
    uint32_t started_tick;
    uint8_t route_count, snr_towards_count, route_back_count, snr_back_count;
    uint32_t route[MT_TRACE_HOPS];
    int8_t snr_towards[MT_TRACE_HOPS];
    uint32_t route_back[MT_TRACE_HOPS];
    int8_t snr_back[MT_TRACE_HOPS];
} MtTrace;

typedef struct {
    bool valid;
    uint32_t uptime_seconds;
    float channel_utilization;
    float air_util_tx;
    uint32_t num_packets_tx;
    uint32_t num_packets_rx;
    uint32_t num_packets_rx_bad;
    uint16_t num_online_nodes;
    uint16_t num_total_nodes;
} MtLocalStats;

typedef struct {
    FuriMutex* mutex;

    MtLinkState link;
    bool synced_once; // a config stream has completed since the app started
    uint32_t my_node_num;
    // The node the node page shows: kept in the table, like this radio, while it is shown.
    uint32_t pinned_num;
    char firmware_version[18];
    uint16_t nodes_received; // node_info frames in the current sync
    MtLocalStats local;

    // The nodes, in groups of MT_NODE_GROUP allocated as the table fills: small blocks,
    // which a heap with holes in it can still give. Reach one with mt_model_node().
    MtNode* node_groups[MT_MAX_NODES / MT_NODE_GROUP];
    uint16_t node_count;

    // text messages: a ring of the newest MT_MAX_MESSAGES, each allocated (mt_model.c)
    MtMessage* messages[MT_MAX_MESSAGES];
    uint16_t message_head; // the oldest one's slot
    uint16_t message_count;
    uint32_t message_seq; // the newest one's seq
    uint32_t read_seq; // the newest one the Messages screen has shown

    char channels[MT_MAX_CHANNELS][MT_CHANNEL_NAME_LEN]; // "" = unnamed or unknown
    // The radio's channels whole (their keys too) and its LoRa settings, as it gave them:
    // what a channel link is made of, and what a set from one is compared with.
    uint8_t channel_roles[MT_CHANNEL_SLOTS]; // MT_CHANNEL_DISABLED...
    MtChannelSettings channel_settings[MT_CHANNEL_SLOTS];
    uint8_t lora_len;
    uint8_t lora[MT_CHANNEL_LORA_LEN];
    // The radio's canned messages, "Hi|Bye|Yes": its Canned Message module's list once it
    // has told us, the firmware's default until then.
    char canned[MT_MESSAGE_LEN];
    // This radio as a contact to share: SharedContact bytes (its number and User), once
    // its own node info has come in.
    uint8_t my_contact[MT_MY_CONTACT_LEN];
    uint16_t my_contact_len;
    // The radio's ringtone (RTTTL; "" until it has said, or when it has none), and whether
    // its External Notification module is set to alert on messages and on the bell.
    char ringtone[MT_RINGTONE_LEN];
    bool extnotif_known;
    bool extnotif_alerts;
    // When this app last gave the radio something to send to the mesh (a tick; 0 = never):
    // the radio is then transmitting, which the band scan must not take for the band.
    uint32_t last_mesh_tx_tick;
    // When the last frame went to the radio (a tick; 0 = never): with last_frame_tick, the
    // home screen's modem lights, as the iOS app shows them.
    uint32_t to_radio_tick;
    // Nodes pushed out of the table, waiting to be written to the node store.
    MtNode evicted[MT_MAX_EVICTED];
    MtEmojiNames* emoji_groups[MT_EMOJI_GROUPS]; // (mt_model_emoji)
    uint16_t emoji_dropped; // given up for want of room (never, with the room above)
    uint8_t evicted_count;
    bool restore_pending; // a node new to the table: the node store may know it
    // Friends: nodes marked in the app, whose coming near is announced.
    uint32_t friends[MT_MAX_FRIENDS];
    uint8_t friend_count;
    // The last friend (or favorite) heard straight after being away, and when (a tick).
    uint32_t friend_near;
    uint32_t friend_near_tick;
    // When anything was last heard (a tick), and the last direct message to this radio.
    uint32_t last_packet_tick;
    uint32_t last_direct_message_tick;
    MtTrace trace;
    // The Flipper's clock is local time and the radio's is UTC. When the radio has the
    // time, what it stamps on packets shows how far apart the two are: the Flipper's
    // minus the radio's, to the quarter hour, once a few packets agree.
    bool clock_offset_learned;
    int32_t clock_offset_s;
    uint8_t hop_limit; // for what we send: the radio's lora.hop_limit

    // link diagnostics
    uint32_t rx_bytes; // every byte from the radio, framed or not
    uint32_t noise_bytes; // bytes outside frames: debug text, or a baud mismatch
    uint32_t baud; // the serial line's speed
    uint32_t frames;
    uint32_t decode_errors;
    uint32_t last_frame_tick;
} MtModel;

MtModel* mt_model_alloc(void);
void mt_model_free(MtModel* model);

void mt_model_lock(MtModel* model);
void mt_model_unlock(MtModel* model);

// Call with the lock held. Returns the node, adding it if new; when the table is full the
// least recently heard node is replaced. Never NULL.
MtNode* mt_model_node_upsert(MtModel* model, uint32_t num);
MtNode* mt_model_node_find(MtModel* model, uint32_t num);

// Call with the lock held. The node at index i of the table (i < node_count).
static inline MtNode* mt_model_node(MtModel* model, uint16_t i) {
    return &model->node_groups[i / MT_NODE_GROUP][i % MT_NODE_GROUP];
}
MtNode* mt_model_my_node(MtModel* model);

// Call with the lock held. A node's emoji names, NULL when it has none kept.
const MtEmojiNames* mt_model_emoji(const MtModel* model, uint32_t num);
// Call with the lock held. Sets a node's emoji names: NULL keeps that one as it is, "" is
// none. With neither left, its entry is freed.
void mt_model_set_emoji(
    MtModel* model,
    MtNode* node,
    const char* short_emoji,
    const char* long_emoji);
// Call with the lock held. A node gone from the table (and written to the store): its emoji
// names are freed, unless it has come back since.
void mt_model_emoji_release(MtModel* model, uint32_t num);

// Call with the lock held. A node's short name for a screen that draws emoji: with them
// when it has any.
static inline const char* mt_model_node_short(const MtModel* model, const MtNode* node) {
    const MtEmojiNames* e = node->emoji ? mt_model_emoji(model, node->num) : NULL;
    return e && e->short_emoji[0] ? e->short_emoji : node->short_name;
}

static inline const char* mt_model_node_long(const MtModel* model, const MtNode* node) {
    const MtEmojiNames* e = node->emoji ? mt_model_emoji(model, node->num) : NULL;
    return e && e->long_emoji[0] ? e->long_emoji : node->long_name;
}

// Call with the lock held. Whether a node is marked as a friend.
bool mt_model_is_friend(const MtModel* model, uint32_t num);
// Call with the lock held. Marks or unmarks one; false when the list is full.
bool mt_model_set_friend(MtModel* model, uint32_t num, bool is_friend);

// Call with the lock held. "Now" in the radio's time, for ages: the Flipper's clock, or the
// newest last_heard when that is ahead of it (a Flipper whose clock was never set).
uint32_t mt_model_now(MtModel* model);

// Call with the lock held. A new message holding text (cut to MT_MESSAGE_LEN - 1 bytes),
// zeroed otherwise but for its seq; the oldest message makes room when the ring is full.
MtMessage* mt_model_message_add(MtModel* model, const char* text);
// Call with the lock held. How many received messages the Messages screen has not shown.
uint16_t mt_model_unread(MtModel* model);
// Call with the lock held. Message i, 0 being the newest; NULL past the end.
MtMessage* mt_model_message_at(MtModel* model, uint16_t i);
// Call with the lock held. Where the message with this seq is (0 = newest), or -1 when
// it is gone (or seq is 0).
int32_t mt_model_message_index(MtModel* model, uint32_t seq);

// Call with the lock held. A channel's name for the screen: its own, or "Primary" / "Ch 3".
void mt_model_channel_name(MtModel* model, uint8_t index, char* dst, size_t dst_size);

// Call with the lock held. Fills order[] (MT_MAX_NODES entries) with indexes for mt_model_node():
// our own radio first, then the most recently heard (to the minute). Returns how many.
uint16_t mt_model_sorted(MtModel* model, uint8_t* order);
