// SPDX-License-Identifier: GPL-3.0-only
#include "mt_contact.h"
#include "mt_link.h"
#include "mt_text.h"

#include <string.h>

static void mt_contact_name(char* dst, size_t dst_size, const MtPbReader* bytes) {
    char name[64];
    size_t len = (size_t)(bytes->end - bytes->p);
    if(len > sizeof(name) - 1) len = sizeof(name) - 1;
    memcpy(name, bytes->p, len);
    name[len] = '\0';
    mt_text_ascii(dst, dst_size, name);
}

// SharedContact: node_num = 1, user = 2. User: id = 1, long_name = 2, short_name = 3,
// public_key = 8.
static bool mt_contact_decode(MtContact* contact) {
    MtPbReader r = {contact->raw, contact->raw + contact->raw_len};
    MtPbReader bytes;
    MtPbReader user = {NULL, NULL};
    uint32_t number;
    uint8_t wire;
    uint64_t value;
    bool has_id = false;

    contact->num = 0;
    contact->long_name[0] = contact->short_name[0] = contact->short_utf8[0] = '\0';
    contact->has_key = false;

    while(r.p < r.end) {
        if(!mt_pb_read_field(&r, &number, &wire, &value, &bytes)) return false;
        if(number == 1 && wire == 0) contact->num = (uint32_t)value;
        if(number == 2 && wire == 2) user = bytes;
    }
    while(user.p < user.end) {
        if(!mt_pb_read_field(&user, &number, &wire, &value, &bytes)) return false;
        if(wire != 2) continue;
        if(number == 1) has_id = bytes.end > bytes.p;
        if(number == 2) mt_contact_name(contact->long_name, sizeof(contact->long_name), &bytes);
        if(number == 3) {
            mt_contact_name(contact->short_name, sizeof(contact->short_name), &bytes);
            size_t len = (size_t)(bytes.end - bytes.p);
            if(len > sizeof(contact->short_utf8) - 1) len = 0; // not a short name: none
            memcpy(contact->short_utf8, bytes.p, len);
            contact->short_utf8[len] = '\0';
        }
        if(number == 8) contact->has_key = bytes.end - bytes.p == 32;
    }
    return contact->num != 0 && has_id;
}

// As the phone apps do, a contact needs a node number and a user id.
static MtContactResult mt_contact_finish(MtLinkResult link, size_t raw_len, MtContact* contact) {
    if(link == MtLinkNone) return MtContactNoLink;
    if(link == MtLinkOther) return MtContactOtherLink;
    if(link == MtLinkBad) return MtContactBadData;
    contact->raw_len = (uint16_t)raw_len;
    return mt_contact_decode(contact) ? MtContactOk : MtContactBadData;
}

MtContactResult mt_contact_from_url(const char* url, MtContact* contact) {
    size_t raw_len = 0;
    MtLinkResult link =
        mt_link_from_url(url, MtLinkContact, contact->raw, sizeof(contact->raw), &raw_len, NULL);
    return mt_contact_finish(link, raw_len, contact);
}

MtContactResult mt_contact_from_tag(const uint8_t* data, size_t size, MtContact* contact) {
    size_t raw_len = 0;
    MtLinkResult link = mt_link_from_tag(
        data, size, MtLinkContact, contact->raw, sizeof(contact->raw), &raw_len, NULL);
    return mt_contact_finish(link, raw_len, contact);
}

size_t mt_contact_link(const uint8_t* raw, size_t raw_len, char* url, size_t url_size) {
    return mt_link_make(MtLinkContact, false, raw, raw_len, url, url_size);
}

size_t mt_contact_tag_data(const char* url, uint8_t* data, size_t size) {
    return mt_link_tag_data(url, data, size);
}
