// Meshtastic links, as the phone apps share them in QR codes and here on NFC tags:
//   https://meshtastic.org/v/#<SharedContact>   a contact
//   https://meshtastic.org/e/#<ChannelSet>      channels (and LoRa settings)
// the data being a protobuf in base64url. Pure C with no Flipper dependencies, so it can
// be unit-tested on a host.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    MtLinkContact,
    MtLinkChannels,
} MtLinkKind;

typedef enum {
    MtLinkOk,
    MtLinkNone, // no link at all (or, for a tag, not an NDEF tag)
    MtLinkOther, // a link, but not one of this kind
    MtLinkBad, // one of this kind whose data is not base64 or does not fit
} MtLinkResult;

// The data of a link of `kind`: decoded to raw (raw_size at most), its length to *raw_len.
// *add (may be NULL) says the link has ?add=true: channels to add, not to replace with.
MtLinkResult mt_link_from_url(
    const char* url,
    MtLinkKind kind,
    uint8_t* raw,
    size_t raw_size,
    size_t* raw_len,
    bool* add);

// The same from the data area of a Type 2 tag (an NTAG or MIFARE Ultralight from page 4
// on): the first link in its NDEF message that is of this kind.
MtLinkResult mt_link_from_tag(
    const uint8_t* data,
    size_t size,
    MtLinkKind kind,
    uint8_t* raw,
    size_t raw_size,
    size_t* raw_len,
    bool* add);

// The link for some data. Returns its length, or 0 when it does not fit in url_size.
size_t mt_link_make(
    MtLinkKind kind,
    bool add,
    const uint8_t* raw,
    size_t raw_len,
    char* url,
    size_t url_size);

// The data area of a Type 2 tag (from page 4 on) holding a link (any URI: https://...,
// geo:...) as its NDEF message. Returns the bytes written, or 0 when it does not fit.
size_t mt_link_tag_data(const char* url, uint8_t* data, size_t size);

// The first link (URI record) on a tag, whole. Returns its length, or 0 for none (or one
// longer than url_size allows).
size_t mt_link_tag_uri(const uint8_t* data, size_t size, char* url, size_t url_size);

// ---- protobuf, just enough to walk the messages in these links

typedef struct {
    const uint8_t* p;
    const uint8_t* end;
} MtPbReader;

bool mt_pb_read_varint(MtPbReader* r, uint64_t* value);
// The next field: its number and wire type, and for a varint its value, for a
// length-delimited one its bytes. Fixed-width fields are stepped over.
bool mt_pb_read_field(
    MtPbReader* r,
    uint32_t* number,
    uint8_t* wire,
    uint64_t* value,
    MtPbReader* bytes);
// Appends a field's key (and for a length-delimited one, wire 2, its length) at out.
// Returns the bytes written (10 at most).
size_t mt_pb_put_key(uint8_t* out, uint32_t number, uint8_t wire, uint32_t length);
