#include <flipper_application.h>
#include "../../metroflip_i.h"

#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/mf_classic/mf_classic_poller.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#include "../../api/metroflip/metroflip_api.h"

#include <dolphin/dolphin.h>
#include <bit_lib.h>
#include <nfc/nfc.h>
#include <nfc/nfc_device.h>
#include "../../metroflip_plugins.h"
#include "common/card_fields.h"

#define TAG "Metroflip:Scene:Troika"

/* A part of the card with the ticket of some means of transport: 32 bytes from this block on. The
 * paper tickets have only one of them.
 *
 * Where its data is comes from the parser of the official firmware (GPLv3) and from Metrodroid
 * (GPLv3+), by Michael Farrell and Vladimir Serbinenko. */
typedef struct {
    const char* title;
    const uint8_t* data;
} TroikaSection;

#define TROIKA_DAY (24 * 60)

// The times are in minutes since the last day before one of these years
enum {
    TroikaSince1992 = 694137600,
    TroikaSince2016 = 1451520000,
    TroikaSince2019 = 1546214400,
};

// What is not there is 0
typedef struct {
    uint32_t number;
    uint32_t since;
    uint32_t use_before;
    uint32_t valid_from;
    uint32_t valid_to;
    uint32_t trip;
    uint32_t trip_metro;
    uint32_t trip_switch;
    uint32_t topup;
    uint32_t balance; // in kopeks
    uint16_t topups;
    uint16_t trips_left;
    uint16_t trips;
    uint16_t validator;
    const char* name;
    const char* transport;
    const char* fare;
    bool has_balance;
    bool has_trips_left;
} TroikaTicket;

static const char* troika_get_name(uint16_t type) {
    switch(type) {
    case 0x5D9A:
    case 0x5D9B:
        return "1 trip";
    case 0x5D9C:
        return "2 trips";
    case 0x5DA0:
        return "20 trips";
    case 0x5DD3:
        return "60 trips";
    default:
        return NULL;
    }
}

// The last vehicle. Below ground, there are two bits for each of those since the trip started
static const char* troika_get_transport(uint8_t kind, uint8_t vehicles) {
    static const char* const names[] = {NULL, "Metro", "Monorail", "MCC"};
    switch(kind) {
    case 1:
        while(vehicles && !(vehicles & 3)) vehicles >>= 2;
        return names[vehicles & 3];
    case 2:
        return "Ground";
    case 3:
        return "MCC";
    default:
        return NULL;
    }
}

// Returns false if there is no ticket
static bool troika_read_ticket(const uint8_t* data, TroikaTicket* ticket) {
#define BITS(position, length) bit_lib_get_bits_32(data, position, length)
    static const uint16_t departments[] = {0x106, 0x108, 0x10A, 0x10E, 0x110, 0x117};
    bool known = false;
    for(size_t i = 0; i < COUNT_OF(departments); i++) known |= BITS(0, 10) == departments[i];
    if(!known) return false;

    memset(ticket, 0, sizeof(TroikaTicket));
    ticket->since = TroikaSince1992;
    ticket->name = troika_get_name(BITS(4, 16));
    ticket->number = BITS(20, 32);

    uint16_t layout = BITS(52, 4);
    if(layout == 0xE) {
        layout = BITS(52, 9);
    } else if(layout == 0xF) {
        layout = BITS(52, 14);
    }

    uint32_t days = 0; // that it is valid for
    uint32_t minutes = 0; // if it is not days
    uint32_t minutes_left = 0; // of these, when the last trip started
    uint8_t transfer = 0; // minutes after the start of the trip
    uint8_t transfer_metro = 0;

    switch(layout) {
    case 0x02:
    case 0x06:
        ticket->use_before = BITS(56, 16) * TROIKA_DAY;
        ticket->trip = BITS(141, 16) * TROIKA_DAY + BITS(129, 12);
        ticket->valid_from = BITS(157, 16) * TROIKA_DAY;
        ticket->valid_to = BITS(173, 16) * TROIKA_DAY;
        if(layout == 0x02) {
            if(ticket->valid_from == 0 || ticket->valid_to == 0) return false;
            ticket->trips = BITS(221, 16);
        } else {
            ticket->has_trips_left = true;
            ticket->trips_left = BITS(197, 10);
            ticket->trips = BITS(223, 16);
            ticket->validator = BITS(193, 4) << 10 | BITS(213, 10);
        }
        break;
    case 0x08:
        ticket->use_before = BITS(56, 16) * TROIKA_DAY;
        ticket->has_trips_left = true;
        ticket->trips_left = BITS(168, 8);
        ticket->valid_from = BITS(128, 16) * TROIKA_DAY;
        days = BITS(144, 8);
        ticket->validator = BITS(177, 15);
        break;
    case 0x0A:
        ticket->since = TroikaSince2016;
        ticket->has_trips_left = true;
        ticket->trips_left = BITS(128, 8);
        ticket->valid_from = BITS(64, 12) * TROIKA_DAY;
        minutes = BITS(76, 19);
        if(BITS(96, 19)) ticket->trip = ticket->valid_from + BITS(96, 19);
        transfer = BITS(119, 7);
        ticket->transport = troika_get_transport(BITS(126, 2), BITS(152, 8));
        ticket->validator = BITS(136, 16);
        break;
    case 0x0C:
    case 0x0D:
        ticket->use_before = BITS(layout == 0x0C ? 56 : 64, 16) * TROIKA_DAY;
        ticket->has_trips_left = true;
        ticket->trips_left = BITS(166, 10);
        ticket->valid_from = BITS(128, 16) * TROIKA_DAY;
        days = BITS(144, 8);
        if(BITS(224, 16)) ticket->trip = BITS(224, 16) * TROIKA_DAY + BITS(240, 11);
        if(layout == 0x0D) {
            transfer = BITS(155, 5) * 5;
            ticket->transport = troika_get_transport(BITS(160, 2), BITS(251, 2));
        }
        ticket->validator = BITS(176, 16);
        break;
    case 0x1C1:
        ticket->use_before = BITS(61, 16) * TROIKA_DAY;
        ticket->has_balance = true;
        ticket->balance = BITS(196, 19);
        if(BITS(144, 16)) ticket->trip = BITS(144, 16) * TROIKA_DAY + BITS(160, 11);
        ticket->transport = troika_get_transport(BITS(171, 2), BITS(173, 2));
        ticket->validator = BITS(128, 16);
        break;
    case 0x1C2: {
        static const char* const transports[] = {NULL, "Metro", "Monorail", "Ground"};
        ticket->use_before = BITS(71, 16) * TROIKA_DAY;
        ticket->has_trips_left = true;
        ticket->trips_left = BITS(167, 10);
        ticket->valid_from = BITS(97, 16) * TROIKA_DAY;
        days = BITS(113, 9);
        minutes = BITS(131, 20);
        minutes_left = BITS(196, 20);
        transfer = BITS(154, 8);
        ticket->transport = transports[BITS(163, 2)];
        ticket->validator = BITS(177, 16);
        break;
    }
    case 0x1C3: {
        static const char* const fares[] = {NULL, "Single", "90 minutes", NULL};
        ticket->since = TroikaSince2016;
        if(BITS(61, 16)) { // this one is still since 1992
            ticket->use_before =
                BITS(61, 16) * TROIKA_DAY - (TroikaSince2016 - TroikaSince1992) / 60;
        }
        ticket->has_balance = true;
        ticket->balance = BITS(188, 22);
        ticket->trip = BITS(144, 23);
        transfer = BITS(171, 7);
        ticket->transport = troika_get_transport(BITS(178, 2), BITS(180, 8));
        ticket->validator = BITS(128, 16);
        ticket->fare = fares[BITS(210, 2)];
        break;
    }
    case 0x1C4:
        ticket->since = TroikaSince2016;
        ticket->use_before = BITS(71, 13) * TROIKA_DAY;
        ticket->trips_left = BITS(169, 10);
        ticket->has_trips_left = ticket->trips_left != 0; // some of these tickets have no limit
        ticket->valid_from = BITS(94, 13) * TROIKA_DAY;
        if(BITS(215, 1)) days = BITS(107, 9);
        minutes = BITS(128, 20);
        minutes_left = BITS(195, 20);
        transfer = BITS(152, 7);
        ticket->transport = troika_get_transport(BITS(159, 2), BITS(161, 8));
        ticket->validator = BITS(179, 16);
        break;
    case 0x1C5:
        ticket->since = TroikaSince2019;
        ticket->use_before = BITS(61, 13) * TROIKA_DAY;
        ticket->has_balance = true;
        ticket->balance = BITS(167, 19);
        ticket->trip = BITS(128, 23);
        transfer_metro = BITS(151, 7);
        transfer = BITS(158, 7);
        ticket->validator = BITS(186, 16);
        ticket->topup = BITS(84, 23);
        ticket->topups = BITS(107, 10);
        break;
    case 0x1C6:
        ticket->since = TroikaSince2019;
        ticket->use_before = BITS(71, 13) * TROIKA_DAY;
        ticket->has_trips_left = true;
        ticket->trips_left = BITS(182, 7);
        ticket->valid_from = BITS(94, 23);
        minutes = BITS(128, 20);
        minutes_left = BITS(148, 20);
        transfer_metro = BITS(168, 7);
        transfer = BITS(175, 7);
        ticket->validator = BITS(189, 16);
        break;
    case 0x3CCB:
    case 0x3C0B:
        ticket->valid_from = BITS(66, 16) * TROIKA_DAY;
        ticket->valid_to = BITS(82, 16) * TROIKA_DAY;
        break;
    default:
        return false;
    }

    if(ticket->valid_from) {
        if(days) {
            ticket->valid_to = ticket->valid_from + days * TROIKA_DAY;
        } else if(minutes) {
            ticket->valid_to = ticket->valid_from + minutes - 1;
        }
        if(minutes_left) ticket->trip = ticket->valid_from + minutes - minutes_left;
    }
    if(ticket->trip) {
        if(transfer_metro) ticket->trip_metro = ticket->trip + transfer_metro;
        if(transfer) ticket->trip_switch = ticket->trip + transfer;
    }
    return true;
#undef BITS
}

static void troika_add_time(
    View* view,
    uint8_t page,
    const char* label,
    const TroikaTicket* ticket,
    uint32_t minutes,
    bool with_time) {
    if(minutes == 0) return;
    DateTime date;
    datetime_timestamp_to_datetime(ticket->since + minutes * 60, &date);
    card_add_date(view, page, label, &date, with_time);
}

// What the overview and the page of the ticket have in common
static void troika_add_value(View* view, uint8_t page, const TroikaTicket* ticket) {
    if(ticket->has_balance) {
        char value[METROFLIP_CARD_VIEW_VALUE_LEN];
        uint32_t kopeks = ticket->balance;
        snprintf(value, sizeof(value), "%lu.%02lu rub", kopeks / 100, kopeks % 100);
        metroflip_card_view_add_field(view, page, "Balance", value, true);
    }
    if(ticket->has_trips_left) card_add(view, page, "Trips Left", "%u", ticket->trips_left);
}

static void troika_add_ticket(View* view, uint8_t page, const TroikaTicket* ticket) {
    card_add(view, page, "Number", "%010lu", ticket->number);
    if(ticket->name) card_add(view, page, "Ticket", "%s", ticket->name);
    troika_add_time(view, page, "Use Before", ticket, ticket->use_before, false);
    troika_add_value(view, page, ticket);
    troika_add_time(view, page, "Valid From", ticket, ticket->valid_from, false);
    troika_add_time(view, page, "Valid To", ticket, ticket->valid_to, false);
    if(ticket->trips) card_add(view, page, "Trips", "%u", ticket->trips);
    troika_add_time(view, page, "Last Trip", ticket, ticket->trip, true);
    troika_add_time(view, page, "Metro At", ticket, ticket->trip_metro, true);
    troika_add_time(view, page, "Changed At", ticket, ticket->trip_switch, true);
    if(ticket->transport) card_add(view, page, "Transport", "%s", ticket->transport);
    if(ticket->validator) card_add(view, page, "Validator", "%05u", ticket->validator);
    if(ticket->fare) card_add(view, page, "Fare", "%s", ticket->fare);
    troika_add_time(view, page, "Last Top-Up", ticket, ticket->topup, true);
    if(ticket->topups) card_add(view, page, "Top-Ups", "%u", ticket->topups);
}

// Populates the card view with the sections that have a ticket, the most important one first
static bool troika_show_sections(Metroflip* app, const TroikaSection* sections, size_t count) {
    View* view = metroflip_card_view_alloc(app);
    metroflip_card_view_set_title(view, "Troika");
    uint8_t overview = metroflip_card_view_add_page(view, "Overview");

    bool found = false;
    for(size_t i = 0; i < count; i++) {
        TroikaTicket ticket;
        if(!troika_read_ticket(sections[i].data, &ticket)) continue;
        if(!found) {
            card_add(view, overview, "Number", "%010lu", ticket.number);
            troika_add_value(view, overview, &ticket);
            found = true;
        }
        troika_add_ticket(
            view, metroflip_card_view_add_page(view, sections[i].title), &ticket);
    }
    if(!found) return false;

    if(app->data_loaded) {
        metroflip_card_view_set_delete(view, true);
    } else {
        metroflip_card_view_set_save(view, true);
    }
    metroflip_card_view_show(app);
    return true;
}

const MfClassicKeyPair troika_1k_keys[16] = {
    {.a = 0xa0a1a2a3a4a5, .b = 0xfbf225dc5d58},
    {.a = 0xa82607b01c0d, .b = 0x2910989b6880},
    {.a = 0x2aa05ed1856f, .b = 0xeaac88e5dc99},
    {.a = 0x2aa05ed1856f, .b = 0xeaac88e5dc99},
    {.a = 0x73068f118c13, .b = 0x2b7f3253fac5},
    {.a = 0xfbc2793d540b, .b = 0xd3a297dc2698},
    {.a = 0x2aa05ed1856f, .b = 0xeaac88e5dc99},
    {.a = 0xae3d65a3dad4, .b = 0x0f1c63013dba},
    {.a = 0xa73f5dc1d333, .b = 0xe35173494a81},
    {.a = 0x69a32f1c2f19, .b = 0x6b8bd9860763},
    {.a = 0x9becdf3d9273, .b = 0xf8493407799d},
    {.a = 0x08b386463229, .b = 0x5efbaecef46b},
    {.a = 0xcd4c61c26e3d, .b = 0x31c7610de3b0},
    {.a = 0xa82607b01c0d, .b = 0x2910989b6880},
    {.a = 0x0e8f64340ba4, .b = 0x4acec1205d75},
    {.a = 0x2aa05ed1856f, .b = 0xeaac88e5dc99},
};

const MfClassicKeyPair troika_4k_keys[40] = {
    {.a = 0xEC29806D9738, .b = 0xFBF225DC5D58}, //1
    {.a = 0xA0A1A2A3A4A5, .b = 0x7DE02A7F6025}, //2
    {.a = 0x2AA05ED1856F, .b = 0xEAAC88E5DC99}, //3
    {.a = 0x2AA05ED1856F, .b = 0xEAAC88E5DC99}, //4
    {.a = 0x73068F118C13, .b = 0x2B7F3253FAC5}, //5
    {.a = 0xFBC2793D540B, .b = 0xD3A297DC2698}, //6
    {.a = 0x2AA05ED1856F, .b = 0xEAAC88E5DC99}, //7
    {.a = 0xAE3D65A3DAD4, .b = 0x0F1C63013DBA}, //8
    {.a = 0xA73F5DC1D333, .b = 0xE35173494A81}, //9
    {.a = 0x69A32F1C2F19, .b = 0x6B8BD9860763}, //10
    {.a = 0x9BECDF3D9273, .b = 0xF8493407799D}, //11
    {.a = 0x08B386463229, .b = 0x5EFBAECEF46B}, //12
    {.a = 0xCD4C61C26E3D, .b = 0x31C7610DE3B0}, //13
    {.a = 0xA82607B01C0D, .b = 0x2910989B6880}, //14
    {.a = 0x0E8F64340BA4, .b = 0x4ACEC1205D75}, //15
    {.a = 0x2AA05ED1856F, .b = 0xEAAC88E5DC99}, //16
    {.a = 0x6B02733BB6EC, .b = 0x7038CD25C408}, //17
    {.a = 0x403D706BA880, .b = 0xB39D19A280DF}, //18
    {.a = 0xC11F4597EFB5, .b = 0x70D901648CB9}, //19
    {.a = 0x0DB520C78C1C, .b = 0x73E5B9D9D3A4}, //20
    {.a = 0x3EBCE0925B2F, .b = 0x372CC880F216}, //21
    {.a = 0x16A27AF45407, .b = 0x9868925175BA}, //22
    {.a = 0xABA208516740, .b = 0xCE26ECB95252}, //23
    {.a = 0xCD64E567ABCD, .b = 0x8F79C4FD8A01}, //24
    {.a = 0x764CD061F1E6, .b = 0xA74332F74994}, //25
    {.a = 0x1CC219E9FEC1, .b = 0xB90DE525CEB6}, //26
    {.a = 0x2FE3CB83EA43, .b = 0xFBA88F109B32}, //27
    {.a = 0x07894FFEC1D6, .b = 0xEFCB0E689DB3}, //28
    {.a = 0x04C297B91308, .b = 0xC8454C154CB5}, //29
    {.a = 0x7A38E3511A38, .b = 0xAB16584C972A}, //30
    {.a = 0x7545DF809202, .b = 0xECF751084A80}, //31
    {.a = 0x5125974CD391, .b = 0xD3EAFB5DF46D}, //32
    {.a = 0x7A86AA203788, .b = 0xE41242278CA2}, //33
    {.a = 0xAFCEF64C9913, .b = 0x9DB96DCA4324}, //34
    {.a = 0x04EAA462F70B, .b = 0xAC17B93E2FAE}, //35
    {.a = 0xE734C210F27E, .b = 0x29BA8C3E9FDA}, //36
    {.a = 0xD5524F591EED, .b = 0x5DAF42861B4D}, //37
    {.a = 0xE4821A377B75, .b = 0xE8709E486465}, //38
    {.a = 0x518DC6EEA089, .b = 0x97C64AC98CA4}, //39
    {.a = 0xBB52F8CCE07F, .b = 0x6B6119752C70}, //40
};

static bool troika_get_card_config(TroikaCardConfig* config, MfClassicType type) {
    bool success = true;

    if(type == MfClassicType1k) {
        config->data_sector = 11;
        config->keys = troika_1k_keys;
    } else if(type == MfClassicType4k) {
        config->data_sector = 8; // Further testing needed
        config->keys = troika_4k_keys;
    } else {
        success = false;
    }

    return success;
}

static bool troika_display_card_view(Metroflip* app) {
    if(app->protocol == NfcProtocolMfUltralight) {
        // A paper ticket, its data starts with the first page after the ones for the lock bits
        const MfUltralightData* data =
            nfc_device_get_data(app->nfc_device, NfcProtocolMfUltralight);
        const TroikaSection ticket = {"Ticket", data->page[4].data};
        return troika_show_sections(app, &ticket, 1);
    }

    // Verify card type
    const MfClassicData* data = nfc_device_get_data(app->nfc_device, NfcProtocolMfClassic);
    TroikaCardConfig cfg = {};
    if(!troika_get_card_config(&cfg, data->type)) return false;

    // Verify key
    const MfClassicSectorTrailer* sec_tr =
        mf_classic_get_sector_trailer_by_sector(data, cfg.data_sector);
    const uint64_t key =
        bit_lib_bytes_to_num_be(sec_tr->key_a.data, COUNT_OF(sec_tr->key_a.data));
    if(key != cfg.keys[cfg.data_sector].a) return false;

    const TroikaSection sections[] = {
        {"Metro", data->block[32].data},
        {"Ediny", data->block[28].data},
        {"TAT", data->block[16].data},
    };
    return troika_show_sections(app, sections, COUNT_OF(sections));
}

bool checked = false;

static NfcCommand troika_poller_callback(NfcGenericEvent event, void* context) {
    furi_assert(context);
    furi_assert(event.event_data);
    furi_assert(event.protocol == NfcProtocolMfClassic);

    NfcCommand command = NfcCommandContinue;
    const MfClassicPollerEvent* mfc_event = event.event_data;
    Metroflip* app = context;

    if(mfc_event->type == MfClassicPollerEventTypeCardDetected) {
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventCardDetected);
        command = NfcCommandContinue;
    } else if(mfc_event->type == MfClassicPollerEventTypeCardLost) {
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventCardLost);
        app->sec_num = 0;
        command = NfcCommandStop;
    } else if(mfc_event->type == MfClassicPollerEventTypeRequestMode) {
        mfc_event->data->poller_mode.mode = MfClassicPollerModeRead;

    } else if(mfc_event->type == MfClassicPollerEventTypeRequestReadSector) {
        MfClassicKey key = {0};
        MfClassicKeyType key_type = MfClassicKeyTypeA;
        bit_lib_num_to_bytes_be(troika_1k_keys[app->sec_num].a, COUNT_OF(key.data), key.data);
        if(!checked) {
            mfc_event->data->read_sector_request_data.sector_num = app->sec_num;
            mfc_event->data->read_sector_request_data.key = key;
            mfc_event->data->read_sector_request_data.key_type = key_type;
            mfc_event->data->read_sector_request_data.key_provided = true;
            app->sec_num++;
            checked = true;
        }
        nfc_device_set_data(
            app->nfc_device, NfcProtocolMfClassic, nfc_poller_get_data(app->poller));
        const MfClassicData* mfc_data = nfc_device_get_data(app->nfc_device, NfcProtocolMfClassic);
        if(mfc_data->type == MfClassicType1k) {
            bit_lib_num_to_bytes_be(troika_1k_keys[app->sec_num].a, COUNT_OF(key.data), key.data);

            mfc_event->data->read_sector_request_data.sector_num = app->sec_num;
            mfc_event->data->read_sector_request_data.key = key;
            mfc_event->data->read_sector_request_data.key_type = key_type;
            mfc_event->data->read_sector_request_data.key_provided = true;
            if(app->sec_num == 16) {
                mfc_event->data->read_sector_request_data.key_provided = false;
                app->sec_num = 0;
            }
            app->sec_num++;
        } else if(mfc_data->type == MfClassicType4k) {
            bit_lib_num_to_bytes_be(troika_4k_keys[app->sec_num].a, COUNT_OF(key.data), key.data);

            mfc_event->data->read_sector_request_data.sector_num = app->sec_num;
            mfc_event->data->read_sector_request_data.key = key;
            mfc_event->data->read_sector_request_data.key_type = key_type;
            mfc_event->data->read_sector_request_data.key_provided = true;
            if(app->sec_num == 40) {
                mfc_event->data->read_sector_request_data.key_provided = false;
                app->sec_num = 0;
            }
            app->sec_num++;
        }
    } else if(mfc_event->type == MfClassicPollerEventTypeSuccess) {
        nfc_device_set_data(
            app->nfc_device, NfcProtocolMfClassic, nfc_poller_get_data(app->poller));
        /* Hand off to the main thread - building/registering/switching the
           card view must not happen on the NFC worker thread. */
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventPollerSuccess);
        command = NfcCommandStop;
    } else if(mfc_event->type == MfClassicPollerEventTypeFail) {
        FURI_LOG_I(TAG, "fail");
        command = NfcCommandStop;
    }

    return command;
}

static void troika_on_enter(Metroflip* app) {
    dolphin_deed(DolphinDeedNfcRead);

    app->sec_num = 0;

    if(app->data_loaded || app->protocol == NfcProtocolMfUltralight) {
        // The scene before this one has read the file, or the ticket
        if(!troika_display_card_view(app)) {
            view_dispatcher_send_custom_event(
                app->view_dispatcher, MetroflipCustomEventWrongCard);
        }
    } else {
        Popup* popup = app->popup;
        popup_set_header(popup, "Scanning...\nApply card\nto the back", 68, 30, AlignLeft, AlignTop);
        popup_set_icon(popup, 0, 3, &I_RFIDDolphinReceive_97x61);

        view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewPopup);
        app->poller = nfc_poller_alloc(app->nfc, NfcProtocolMfClassic);
        nfc_poller_start(app->poller, troika_poller_callback, app);

        metroflip_app_blink_start(app);
    }
}

static bool troika_on_event(Metroflip* app, SceneManagerEvent event) {
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == MetroflipCustomEventPollerSuccess) {
            /* Read finished on the worker thread; build the card view here on
               the main/GUI thread. */
            metroflip_app_blink_stop(app);
            if(!troika_display_card_view(app)) {
                view_dispatcher_send_custom_event(
                    app->view_dispatcher, MetroflipCustomEventWrongCard);
            }
            consumed = true;
        } else if(event.event == MetroflipCustomEventCardDetected) {
            Popup* popup = app->popup;
            popup_set_header(popup, "Card found!\nDon't move...", 68, 30, AlignLeft, AlignTop);
            consumed = true;
        } else if(event.event == MetroflipCustomEventCardLost) {
            Popup* popup = app->popup;
            popup_set_header(popup, "Card lost!\nTry again", 68, 30, AlignLeft, AlignTop);
            consumed = true;
        } else if(event.event == MetroflipCustomEventWrongCard) {
            Popup* popup = app->popup;
            popup_set_header(popup, "Wrong card", 68, 30, AlignLeft, AlignTop);
            consumed = true;
        } else if(event.event == MetroflipCustomEventPollerFail) {
            Popup* popup = app->popup;
            popup_set_header(popup, "Read failed", 68, 30, AlignLeft, AlignTop);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, MetroflipSceneStart);
        consumed = true;
    }

    return consumed;
}

static void troika_on_exit(Metroflip* app) {

    widget_reset(app->widget);
    popup_reset(app->popup);
    metroflip_app_blink_stop(app);

    if(app->poller && !app->data_loaded) {
        nfc_poller_stop(app->poller);
        nfc_poller_free(app->poller);
        app->poller = NULL;
    }
}

/* Actual implementation of app<>plugin interface */
static const MetroflipPlugin troika_plugin = {
    .card_name = "Troika",
    .plugin_on_enter = troika_on_enter,
    .plugin_on_event = troika_on_event,
    .plugin_on_exit = troika_on_exit,

};

/* Plugin descriptor to comply with basic plugin specification */
static const FlipperAppPluginDescriptor troika_plugin_descriptor = {
    .appid = METROFLIP_SUPPORTED_CARD_PLUGIN_APP_ID,
    .ep_api_version = METROFLIP_SUPPORTED_CARD_PLUGIN_API_VERSION,
    .entry_point = &troika_plugin,
};

/* Plugin entry point - must return a pointer to const descriptor  */
const FlipperAppPluginDescriptor* troika_plugin_ep(void) {
    return &troika_plugin_descriptor;
}
