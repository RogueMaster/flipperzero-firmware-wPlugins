// A Meshtastic contact as the phone apps share it: the link in a contact's QR code,
// https://meshtastic.org/v/#<SharedContact, base64url>, here read from an NFC tag's NDEF
// message. Pure C with no Flipper dependencies, so it can be unit-tested on a host.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MT_CONTACT_LONG_NAME_LEN  40
#define MT_CONTACT_SHORT_NAME_LEN 5
#define MT_CONTACT_SHORT_UTF8_LEN 20
// A SharedContact's bytes: a User at its largest is about 120.
#define MT_CONTACT_RAW_LEN        192
// The longest link taken from a tag.
#define MT_CONTACT_URL_LEN        320

typedef struct {
    uint32_t num;
    // Drawable, as mt_text_ascii leaves them; "" when the contact's has nothing drawable.
    char long_name[MT_CONTACT_LONG_NAME_LEN];
    char short_name[MT_CONTACT_SHORT_NAME_LEN];
    char short_utf8[MT_CONTACT_SHORT_UTF8_LEN]; // as it came: it may be an emoji
    bool has_key; // it carries the node's public key: direct messages to it can be encrypted
    // The SharedContact as it was shared, to hand to the radio unchanged.
    uint8_t raw[MT_CONTACT_RAW_LEN];
    uint16_t raw_len;
} MtContact;

typedef enum {
    MtContactOk,
    MtContactNoLink, // the tag has no NDEF link at all (or is not an NDEF tag)
    MtContactOtherLink, // it has one, but not a Meshtastic contact's
    MtContactBadData, // a contact link whose data does not decode to a contact
} MtContactResult;

// From a contact link. As the phone apps do, a contact needs a node number and a user id.
MtContactResult mt_contact_from_url(const char* url, MtContact* contact);

// From the data area of a Type 2 tag (an NTAG or MIFARE Ultralight from page 4 on): the
// first link in its NDEF message that is a contact's.
MtContactResult mt_contact_from_tag(const uint8_t* data, size_t size, MtContact* contact);

// The other way round, to share a contact.

// The contact link for a SharedContact's bytes. Returns its length, or 0 when it does
// not fit in url_size.
size_t mt_contact_link(const uint8_t* raw, size_t raw_len, char* url, size_t url_size);

// The data area of a Type 2 tag (from page 4 on) holding that link as its NDEF message.
// Returns the bytes written, or 0 when the link is not an https:// one or does not fit.
size_t mt_contact_tag_data(const char* url, uint8_t* data, size_t size);
