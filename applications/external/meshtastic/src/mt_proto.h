// Protocol worker: the only thread that touches the serial port.
// Speaks the Meshtastic Client API (ToRadio / FromRadio) in PROTO mode and keeps the model current.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_contact.h"
#include "mt_model.h"
#include "mt_store.h"

#define MT_DEFAULT_BAUD 115200

typedef struct MtProto MtProto;

// Called from the worker thread after each change to the model (outside the model lock).
typedef void (*MtProtoChangedCallback)(void* context);

// Called from the worker thread with every frame the radio sent, whole (a FromRadio
// protobuf), before the app makes anything of it.
typedef void (*MtProtoFrameCallback)(void* context, const uint8_t* frame, size_t len);

MtProto* mt_proto_alloc(MtModel* model, uint32_t baud);
// The serial line's speed: before the start, or while running (the radio is asked for
// its state again at the new speed).
void mt_proto_set_baud(MtProto* proto, uint32_t baud);
void mt_proto_free(MtProto* proto);

void mt_proto_set_changed_callback(MtProto* proto, MtProtoChangedCallback callback, void* context);
// Set before mt_proto_start.
void mt_proto_set_frame_callback(MtProto* proto, MtProtoFrameCallback callback, void* context);

// Starts the worker: opens serial, sends want_config, then heartbeats and periodic node refreshes.
void mt_proto_start(MtProto* proto);

// For `mesh mem`: the worker's stack, and the least of it left free so far, in bytes.
uint32_t mt_proto_worker_stack(void);
uint32_t mt_proto_worker_stack_free(MtProto* proto);
// Stops the worker and closes serial.
void mt_proto_stop(MtProto* proto);

// Sends a text message: to a node, or to everyone on a channel with to = MT_BROADCAST.
// It appears in the model's messages as MtMessageSending and is followed there.
// Safe to call from any thread; returns false when too many are still waiting to go out.
bool mt_proto_send_text(MtProto* proto, uint32_t to, uint8_t channel, const char* text);

// Gives the radio a contact (from a contact link): it goes into the radio's node database
// with its public key, as when a phone app scans a contact's QR code, and into the model's
// nodes. The radio does not answer this. Safe to call from any thread; returns false when
// too many packets are still waiting to go out.
bool mt_proto_add_contact(MtProto* proto, const MtContact* contact);

// Writes channels (and LoRa settings, when the plan has them) to the radio, as one batch
// of settings, then reads its channels again. A plan with LoRa settings restarts the
// radio. Safe to call from any thread; false when another plan is still on its way.
bool mt_proto_apply_channels(MtProto* proto, const MtChannelPlan* plan);

// Makes a place the radio's fixed position (AdminMessage.set_fixed_position), as a
// phone app does from its map, and puts it in the model at once. alt_m may be NULL.
// Safe to call from any thread.
void mt_proto_set_position(MtProto* proto, int32_t lat_i, int32_t lon_i, const int32_t* alt_m);

// Every node in the node store, after what the table heard lately is written there.
// Called from any thread but the worker's; it waits for that write (3 s at most).
void mt_proto_store_scan(
    MtProto* proto,
    void (*callback)(void* context, const MtStoreRecord* record),
    void* context);

// Gives the radio a new list of canned messages ("Hi|Bye|Yes", 200 bytes at most), as
// the phone apps' Canned Message settings do, and puts it in the model at once. Any thread.
void mt_proto_set_canned(MtProto* proto, const char* list);

// Sends a temperature (tenths of a degree Celsius) and a humidity (percent; 0xFF for
// none) to the mesh as this radio's environment telemetry, on the primary channel.
// Safe to call from any thread; a reading not yet sent is replaced.
void mt_proto_send_environment(MtProto* proto, int16_t temperature_c10, uint8_t humidity);

// The speaker: when wanted, the radio's External Notification module is switched on to
// alert on messages and on the bell character (its other settings are kept), once after a
// sync that shows it is not. That restarts the radio. Safe to call from any thread.
void mt_proto_set_speaker(MtProto* proto, bool wanted);

// The radio's clock: when `enabled` and the Flipper's clock is `offset_s` ahead of UTC
// (`offset_known`; it holds local time), the radio is given the time after each first
// sync, as a phone does. Without a known offset nothing is sent. Safe from any thread.
void mt_proto_set_clock(MtProto* proto, bool enabled, bool offset_known, int32_t offset_s);

// Asks the mesh for the route to a node; the model's `trace` follows it. Safe to call from
// any thread.
void mt_proto_traceroute(MtProto* proto, uint32_t to);

// Asks the radio for a fresh config and node list (ignored while one is still streaming).
void mt_proto_request_sync(MtProto* proto);
