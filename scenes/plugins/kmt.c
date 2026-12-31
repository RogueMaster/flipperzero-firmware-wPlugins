/* Kartu Multi Trip, the card for the trains of Jakarta, and the card of its metro (MRT). What their
 * data means comes from Metrodroid (GPLv3+), Copyright 2018, 2019 Bondan Sumbodo */
#include "common/card_fields.h"
#include "../../metroflip_plugins.h"

#include <bit_lib.h>
#include <dolphin/dolphin.h>
#include <nfc/nfc_device.h>
#include <nfc/nfc_poller.h>
#include <nfc/protocols/felica/felica_poller.h>

#define KMT_SYSTEM 0x90B7
#define MRT_SYSTEM 0x9373

typedef enum {
    KmtServiceBalance = 0x1017,
    KmtServiceHistory = 0x200F, // the last transaction comes first
    KmtServiceNumber = 0x300B,
    MrtServiceBalance = 0x10D7,
    MrtServiceNumber = 0x100B, // nobody knows how it is written. It is only saved
} KmtService;

static const struct {
    uint16_t system;
    uint16_t code;
    uint8_t block_count; // that are read at most
} kmt_services[] = {
    {KMT_SYSTEM, KmtServiceBalance, 1},
    {KMT_SYSTEM, KmtServiceNumber, 1},
    {KMT_SYSTEM, KmtServiceHistory, 20},
    {MRT_SYSTEM, MrtServiceBalance, 1},
    {MRT_SYSTEM, MrtServiceNumber, 1},
};

#define KMT_BLOCK_COUNT (1 + 1 + 20)

typedef enum {
    KmtTransactionTopupMachine = 0,
    KmtTransactionTrip = 1,
    KmtTransactionTopupCounter = 2,
} KmtTransaction;

/* The blocks are in their order. Their own number is of no use, as the firmware reads those from
 * ten on wrong when it opens a file */
static const uint8_t* kmt_get_block(const FelicaData* data, KmtService service, uint8_t number) {
    for(size_t i = 0; i < simple_array_get_count(data->systems); i++) {
        const FelicaSystem* system = simple_array_cget(data->systems, i);
        if(system->system_code != KMT_SYSTEM && system->system_code != MRT_SYSTEM) continue;
        for(size_t j = 0; j < simple_array_get_count(system->public_blocks); j++) {
            const FelicaPublicBlock* block = simple_array_cget(system->public_blocks, j);
            if(block->service_code == service && number-- == 0) return block->block.data;
        }
    }
    return NULL;
}

/* The number is written as text. If it is not, its bytes take two lines */
static void kmt_add_number(View* view, uint8_t page, const uint8_t* block) {
    char text[FELICA_DATA_BLOCK_SIZE + 1];
    size_t length = 0;
    while(length < FELICA_DATA_BLOCK_SIZE && block[length] >= ' ' && block[length] <= '~') {
        text[length] = block[length];
        length++;
    }
    if(length == FELICA_DATA_BLOCK_SIZE) {
        text[length] = '\0';
        metroflip_card_view_add_field(view, page, "Number", text, false);
        return;
    }
    for(size_t i = 0; i < FELICA_DATA_BLOCK_SIZE; i++) {
        size_t digit = 2 * i % FELICA_DATA_BLOCK_SIZE;
        snprintf(&text[digit], 3, "%02X", block[i]);
        if(digit + 2 == FELICA_DATA_BLOCK_SIZE) {
            bool is_first = i < FELICA_DATA_BLOCK_SIZE / 2;
            metroflip_card_view_add_field(view, page, is_first ? "Number" : "", text, false);
        }
    }
}

/* The card counts the seconds since 2000 in UTC, and did so with a clock that was six hours fast
 * until about 2019 */
static void kmt_add_time(View* view, uint8_t page, uint32_t seconds) {
    if(seconds == 0) return;
    const uint32_t days_until_1997 = 3 * 365;
    const uint32_t days_until_2019 = 19 * 365 + 5;
    uint32_t minutes = seconds / 60 + 7 * 60;
    if(minutes < days_until_2019 * MINUTES_PER_DAY) minutes -= 6 * 60;
    card_add_minutes(view, page, "Date", minutes + days_until_1997 * MINUTES_PER_DAY, true);
}

static bool kmt_add_transaction(View* view, const uint8_t* block) {
    uint16_t station = bit_lib_bytes_to_num_be(&block[8], 2);
    if(block[0] == 0 || station == 0) return false; // not used yet

    KmtTransaction type = block[12];
    bool is_topup = type == KmtTransactionTopupMachine || type == KmtTransactionTopupCounter;
    uint8_t page = metroflip_card_view_add_page(
        view, is_topup ? "Top-up" : (type == KmtTransactionTrip ? "Trip" : "Transaction"));
    kmt_add_time(view, page, bit_lib_bytes_to_num_be(block, 4));

    char id[8];
    snprintf(id, sizeof(id), "%04X", station);
    // Only the gate at the end of the trip is written to the card
    card_add_name(
        view,
        page,
        type == KmtTransactionTrip ? "Exit" : "Station",
        APP_ASSETS_PATH("kmt/stations.txt"),
        id);
    card_add(
        view,
        page,
        type == KmtTransactionTrip ? "Fare" : "Amount",
        "%lu IDR",
        (uint32_t)bit_lib_bytes_to_num_be(&block[4], 4));
    if(is_topup) {
        card_add(view, page, "At", type == KmtTransactionTopupMachine ? "Machine" : "Counter");
    }
    return true;
}

static void kmt_show(Metroflip* app) {
    const FelicaData* data = nfc_device_get_data(app->nfc_device, NfcProtocolFelica);
    const uint8_t* balance = kmt_get_block(data, KmtServiceBalance, 0);
    const uint8_t* number = kmt_get_block(data, KmtServiceNumber, 0);
    bool is_mrt = !balance && !number;
    if(is_mrt) balance = kmt_get_block(data, MrtServiceBalance, 0);
    if(!balance && !number) {
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventWrongCard);
        return;
    }

    View* view = metroflip_card_view_alloc(app);
    metroflip_card_view_set_title(view, is_mrt ? "MRT Jakarta" : "Kartu Multi Trip");
    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    if(balance) {
        char value[24];
        snprintf(value, sizeof(value), "%ld IDR", (int32_t)bit_lib_bytes_to_num_le(balance, 4));
        metroflip_card_view_add_field(view, page, "Balance", value, true);
    }
    if(number) kmt_add_number(view, page, number);
    if(balance) {
        card_add(
            view, page, "Transactions", "%lu", (uint32_t)bit_lib_bytes_to_num_be(&balance[13], 3));
    }
    if(is_mrt) { // it has no list of them
        int32_t amount = bit_lib_bytes_to_num_le(&balance[4], 4);
        if(amount) card_add(view, page, "Last Amount", "%ld IDR", amount);
    }

    for(uint8_t i = 0; i < UINT8_MAX; i++) {
        const uint8_t* block = kmt_get_block(data, KmtServiceHistory, i);
        if(!block) break;
        kmt_add_transaction(view, block);
    }

    if(app->data_loaded) {
        metroflip_card_view_set_delete(view, true);
    } else {
        metroflip_card_view_set_save(view, true);
    }
    metroflip_card_view_show(app);
}

static uint8_t kmt_failures;

/* Read what the card shows to everybody. This starts again if the card was moved */
static NfcCommand kmt_poller_callback(NfcGenericEventEx event, void* context) {
    Metroflip* app = context;
    const NfcEvent* nfc_event = event.parent_event_data;
    if(nfc_event->type != NfcEventTypePollerReady) return NfcCommandContinue;

    // This is the poller's own data, and the number of the chip in it goes into each command
    FelicaPoller* poller = event.poller;
    FelicaData* data = (FelicaData*)nfc_poller_get_data(app->poller);
    if(felica_poller_activate(poller, data) != FelicaErrorNone) return NfcCommandContinue;

    FelicaPublicBlock blocks[KMT_BLOCK_COUNT];
    size_t count = 0;
    uint16_t system_code = KMT_SYSTEM;
    for(size_t i = 0; i < COUNT_OF(kmt_services); i++) {
        if(count == 0) system_code = kmt_services[i].system;
        if(kmt_services[i].system != system_code) break;
        for(uint8_t j = 0; j < kmt_services[i].block_count; j++) {
            FelicaPollerReadCommandResponse* response;
            if(felica_poller_read_blocks(poller, 1, &j, kmt_services[i].code, &response) !=
               FelicaErrorNone) {
                // The card of the metro may not answer to a service that it does not have. If this
                // is no such card or happens for the first time, then it was moved
                if(++kmt_failures < 3 || (count > 0 && system_code == KMT_SYSTEM) ||
                   felica_poller_activate(poller, data) != FelicaErrorNone) {
                    return NfcCommandContinue;
                }
                break;
            }
            if(response->SF1 != 0) break; // there are no more blocks
            blocks[count].service_code = kmt_services[i].code;
            blocks[count].block_idx = j;
            memcpy(blocks[count].block.data, response->data, FELICA_DATA_BLOCK_SIZE);
            count++;
        }
    }

    // In the form in which the NFC app saves such a card
    felica_get_workflow_type(data);
    simple_array_init(data->systems, 1);
    FelicaSystem* system = simple_array_get(data->systems, 0);
    system->system_code = system_code;
    if(count) {
        simple_array_init(system->public_blocks, count);
        memcpy(simple_array_get(system->public_blocks, 0), blocks, count * sizeof(blocks[0]));
    }
    nfc_device_set_data(app->nfc_device, NfcProtocolFelica, data);
    view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventPollerSuccess);
    return NfcCommandStop;
}

static void kmt_stop(Metroflip* app) {
    if(!app->poller) return;
    nfc_poller_stop(app->poller);
    nfc_poller_free(app->poller);
    app->poller = NULL;
    metroflip_app_blink_stop(app);
}

static void kmt_on_enter(Metroflip* app) {
    dolphin_deed(DolphinDeedNfcRead);
    if(app->data_loaded) {
        kmt_show(app);
        return;
    }

    kmt_failures = 0;
    popup_set_header(app->popup, "Jakarta card\nReading...", 68, 30, AlignLeft, AlignTop);
    app->poller = nfc_poller_alloc(app->nfc, NfcProtocolFelica);
    nfc_poller_start_ex(app->poller, kmt_poller_callback, app);
    metroflip_app_blink_start(app);
}

static bool kmt_on_event(Metroflip* app, SceneManagerEvent event) {
    if(event.type != SceneManagerEventTypeCustom ||
       event.event != MetroflipCustomEventPollerSuccess) {
        return false; // the parse scene takes care of the back button
    }
    kmt_stop(app);
    kmt_show(app);
    return true;
}

static void kmt_on_exit(Metroflip* app) {
    kmt_stop(app);
    popup_reset(app->popup);
}

static const MetroflipPlugin kmt_plugin = {
    .card_name = "Kartu Multi Trip",
    .plugin_on_enter = kmt_on_enter,
    .plugin_on_event = kmt_on_event,
    .plugin_on_exit = kmt_on_exit,
};

static const FlipperAppPluginDescriptor kmt_plugin_descriptor = {
    .appid = METROFLIP_SUPPORTED_CARD_PLUGIN_APP_ID,
    .ep_api_version = METROFLIP_SUPPORTED_CARD_PLUGIN_API_VERSION,
    .entry_point = &kmt_plugin,
};

const FlipperAppPluginDescriptor* kmt_plugin_ep(void) {
    return &kmt_plugin_descriptor;
}
