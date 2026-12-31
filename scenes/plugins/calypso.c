#include "../../metroflip_i.h"
#include "../../api/metroflip/metroflip_api.h"
#include "../../api/calypso/calypso_structure.h"
#include "../../api/calypso/transit/ticketing.h"
#include "../../metroflip_plugins.h"
#include "common/chip_retry.h"

#include <nfc/protocols/iso14443_4b/iso14443_4b_poller.h>

#define TAG "Metroflip:Scene:Calypso"

// The longest command is the Navigo AID selection, the longest answer is a 256-byte frame
#define CALYPSO_TX_BUFFER_SIZE 16
#define CALYPSO_RX_BUFFER_SIZE 256

// SELECT APPLICATION by partial AID (Calypso RID) - used when CLA 0x94 is rejected
static const uint8_t calypso_aid_select[] = {
    0x00, 0xA4, 0x04, 0x00, 0x05, // CLA=00 INS=A4 P1=04(by name) P2=00 Lc=05
    0xA0, 0x00, 0x00, 0x04, 0x04 // Calypso RID
};

// SELECT APPLICATION by full Navigo AID - for new Navigo variants that reject partial AID
static const uint8_t calypso_navigo_aid_select[] = {
    0x00, 0xA4, 0x04, 0x00, 0x0A, // CLA=00 INS=A4 P1=04(by name) P2=00 Lc=0A
    0xA0, 0x00, 0x00, 0x04, 0x04, // Calypso RID
    0x01, 0x25, 0x09, 0x01, 0x01 // Navigo PIX
};

// The standard names of the ticketing application, for the cards that know none of the above
static const char* const calypso_application_names[] = {"1TIC.ICA", "3MTR.ICA"};

#define CALYPSO_NAME_LENGTH 8

typedef enum {
    CalypsoFileIcc = 0x0002, // Serial number of the card
    CalypsoFileMobibEvents = 0x0017, // Only read by its short number, there is no other
    CalypsoFilePurse = 0x1000, // The directory that holds the two logs of the purse
    CalypsoFilePurseTopup = 0x1014,
    CalypsoFilePursePayments = 0x1015,
    CalypsoFileTicketing = 0x2000, // The directory that holds the files below
    CalypsoFileEnvironment = 0x2001,
    CalypsoFileEvents = 0x2010,
    CalypsoFileContracts = 0x2020,
    CalypsoFileMoreContracts = 0x2030,
    CalypsoFileCounter1 = 0x202A,
    CalypsoFileCounter2 = 0x202B,
    CalypsoFileCounter3 = 0x202C,
    CalypsoFileCounter4 = 0x202D,
    CalypsoFileSpecialEvents = 0x2040,
    CalypsoFileContractList = 0x2050,
    CalypsoFileCounters = 0x2069,
    CalypsoFileMaster = 0x3F00, // The directory at the top of the card
} CalypsoFile;

typedef enum {
    CalypsoStatusOk,
    CalypsoStatusMissing, // The card refused, or the saved file does not have the record
    CalypsoStatusInvalid, // The answer is too short to have a status word
    CalypsoStatusLost, // The card does not answer
} CalypsoStatus;

static ChipRetry calypso_retry;

/* Where the records come from: a card (live read), or a saved file (replay) */
typedef struct {
    Metroflip* app;

    // Live read. The poller is NULL in a replay
    Iso14443_4bPoller* poller;
    BitBuffer* tx_buffer;
    BitBuffer* rx_buffer;
    uint8_t class_byte;
    uint8_t select_mode;
    bool short_numbers; // the files are not selected, every command has the short number of its file
    bool is_lost; // the card was moved while it was read

    // Replay
    FlipperFormat* file;

    // The last record read, padded with zeros
    uint8_t record[CALYPSO_RECORD_SIZE];
} CalypsoReader;

/* Send a command. The answer is left in rx_buffer, without its status word */
static CalypsoStatus
    calypso_exchange(CalypsoReader* reader, const uint8_t* command, size_t size) {
    BitBuffer* rx_buffer = reader->rx_buffer;
    bit_buffer_copy_bytes(reader->tx_buffer, command, size);
    bit_buffer_reset(rx_buffer);

    Iso14443_4bError error =
        iso14443_4b_poller_send_block(reader->poller, reader->tx_buffer, rx_buffer);
    if(error != Iso14443_4bErrorNone) {
        FURI_LOG_E(TAG, "iso14443_4b_poller_send_block error %d", error);
        return CalypsoStatusLost;
    }

    size_t length = bit_buffer_get_size_bytes(rx_buffer);
    if(length < 2) {
        FURI_LOG_E(TAG, "Response too short: %zu byte(s)", length);
        return CalypsoStatusInvalid;
    }

    // 6A82: file not found, 6A83: record not found, 6982: security status not satisfied
    uint8_t sw1 = bit_buffer_get_byte(rx_buffer, length - 2);
    uint8_t sw2 = bit_buffer_get_byte(rx_buffer, length - 1);
    if(sw1 == 0x6C && size == 5 && command[4] == CALYPSO_RECORD_SIZE && sw2 < command[4]) {
        // The records of this file are shorter, and the card wants to be asked for that
        const uint8_t again[] = {command[0], command[1], command[2], command[3], sw2};
        return calypso_exchange(reader, again, sizeof(again));
    }
    if(sw1 != 0x90 || sw2 != 0x00) {
        FURI_LOG_I(TAG, "Command %02X refused: %02X%02X", command[1], sw1, sw2);
        return CalypsoStatusMissing;
    }

    bit_buffer_set_size_bytes(rx_buffer, length - 2);
    return CalypsoStatusOk;
}

/* Same, for a card that is known to be there: without its answer, not all of it has been read */
static CalypsoStatus calypso_command(CalypsoReader* reader, const uint8_t* command, size_t size) {
    CalypsoStatus status = calypso_exchange(reader, command, size);
    if(status == CalypsoStatusLost || status == CalypsoStatusInvalid) reader->is_lost = true;
    return status;
}

/* The short number of a file. Some are in the Calypso specification, Metrodroid found the others */
static uint8_t calypso_short_number(CalypsoFile file) {
    switch(file) {
    case CalypsoFileEnvironment:
        return 0x07;
    case CalypsoFileEvents:
        return 0x08;
    case CalypsoFileContracts:
        return 0x09;
    case CalypsoFileMoreContracts:
        return 0x06;
    case CalypsoFileCounter1:
    case CalypsoFileCounter2:
    case CalypsoFileCounter3:
    case CalypsoFileCounter4:
        return 0x0A + (file - CalypsoFileCounter1);
    case CalypsoFileCounters:
        return 0x19;
    case CalypsoFileSpecialEvents:
        return 0x1D;
    case CalypsoFileContractList:
        return 0x1E;
    case CalypsoFilePurseTopup:
        return 0x14;
    case CalypsoFilePursePayments:
        return 0x15;
    default:
        return file; // CalypsoFileIcc and CalypsoFileMobibEvents
    }
}

static CalypsoStatus calypso_select(CalypsoReader* reader, CalypsoFile file) {
    // In a saved file, the records are found by their name
    if(!reader->poller || reader->short_numbers) return CalypsoStatusOk;

    const uint8_t command[] = {
        reader->class_byte, 0xA4, reader->select_mode, 0x00, 0x02, file >> 8, file & 0xFF, 0x00};
    return calypso_command(reader, command, sizeof(command));
}

/* Select an application by its name, from wherever the card is */
static CalypsoStatus calypso_select_name(CalypsoReader* reader, const char* name) {
    uint8_t command[5 + CALYPSO_NAME_LENGTH + 1] = {0x00, 0xA4, 0x04, 0x00, CALYPSO_NAME_LENGTH};
    memcpy(&command[5], name, CALYPSO_NAME_LENGTH);
    CalypsoStatus status = calypso_command(reader, command, sizeof(command));
    if(status == CalypsoStatusMissing) {
        // The last byte asks for an answer, not all cards allow that
        status = calypso_command(reader, command, sizeof(command) - 1);
    }
    return status;
}

/* Read a record of the selected file. Live reads are added to the data to save */
static CalypsoStatus calypso_read(CalypsoReader* reader, CalypsoFile file, uint8_t number) {
    memset(reader->record, 0, sizeof(reader->record));

    char name[24];
    snprintf(name, sizeof(name), "AID %04X FID %02X", file, number);

    if(!reader->poller) {
        flipper_format_rewind(reader->file);
        bool found = flipper_format_read_hex(
            reader->file, name, reader->record, sizeof(reader->record));
        return found ? CalypsoStatusOk : CalypsoStatusMissing;
    }

    // 4: the number is the one of a record
    uint8_t mode = reader->short_numbers ? calypso_short_number(file) << 3 | 4 : 4;
    const uint8_t command[] = {reader->class_byte, 0xB2, number, mode, CALYPSO_RECORD_SIZE};
    CalypsoStatus status = calypso_command(reader, command, sizeof(command));
    if(status != CalypsoStatusOk) return status;

    size_t length = bit_buffer_get_size_bytes(reader->rx_buffer);
    bit_buffer_write_bytes_mid(
        reader->rx_buffer, reader->record, 0, MIN(length, sizeof(reader->record)));

    FuriString* file_data = reader->app->calypso_file_data;
    if(furi_string_empty(file_data)) {
        furi_string_set(file_data, "Version: 1\nDevice Type: Calypso\nCard Type: calypso\n");
    }
    furi_string_cat_printf(file_data, "%s: ", name);
    for(size_t i = 0; i < sizeof(reader->record); i++) {
        furi_string_cat_printf(file_data, "%02X ", reader->record[i]);
    }
    furi_string_cat(file_data, "\n");
    return CalypsoStatusOk;
}

/* ── Card view helpers ── */

/* Add a page with a field for every "Label: value" line of the text, which is then emptied for
 * the next page. The lines without a label are plain text, a leading star highlights the field. */
static void calypso_add_page(View* view, const char* header, FuriString* text) {
    uint8_t page = metroflip_card_view_add_page(view, header);

    const char* s = furi_string_get_cstr(text);
    while(*s) {
        size_t len = strcspn(s, "\n");
        char line[64];
        strlcpy(line, s, MIN(len + 1, sizeof(line)));
        s += len;
        if(*s) s++;

        bool highlight = line[0] == '*';
        char* label = highlight ? line + 1 : line;
        char* value = strstr(label, ": ");
        if(value) {
            *value = '\0';
            value += 2;
        } else {
            value = label;
            label = "";
        }
        metroflip_card_view_add_field(view, page, label, value, highlight);
    }

    furi_string_reset(text);
}

static void calypso_add_numbered_page(View* view, const char* name, int number, FuriString* text) {
    char header[METROFLIP_CARD_VIEW_HEADER_LEN];
    snprintf(header, sizeof(header), "%s %d", name, number);
    calypso_add_page(view, header, text);
}

static void calypso_show_navigo(const CalypsoContext* card, View* view, FuriString* text) {
    const NavigoCardData* navigo = card->navigo;
    metroflip_card_view_set_title(view, "Navigo");

    if(card->card_number != 0) {
        furi_string_cat_printf(text, "Number: %u\n", card->card_number);
    } else {
        // Paper / anonymous ticket - no ICC serial
        furi_string_cat(text, "Anonymous ticket\n");
    }
    show_navigo_environment_info(&navigo->environment, &navigo->holder, text);
    calypso_add_page(view, "Environment", text);

    for(int i = 0; i < NAVIGO_CONTRACT_COUNT; i++) {
        if(!navigo->contracts[i].present) continue;
        show_navigo_contract_info(&navigo->contracts[i], text);
        calypso_add_numbered_page(view, "Contract", i + 1, text);
    }
    for(int i = 0; i < card->events_count; i++) {
        show_navigo_event_info(&navigo->events[i], navigo->contracts, text);
        calypso_add_numbered_page(view, "Event", i + 1, text);
    }
    for(int i = 0; i < card->special_events_count; i++) {
        show_navigo_special_event_info(&navigo->special_events[i], text);
        calypso_add_numbered_page(view, "Special Ev.", i + 1, text);
    }
}

static void calypso_show_opus(const CalypsoContext* card, View* view, FuriString* text) {
    const OpusCardData* opus = card->opus;
    metroflip_card_view_set_title(view, "Opus");

    if(card->card_number != 0) {
        furi_string_cat_printf(text, "Number: %u\n", card->card_number);
    }
    show_opus_environment_info(&opus->environment, text);
    calypso_add_page(view, "Environment", text);

    for(int i = 0; i < OPUS_CONTRACT_COUNT; i++) {
        if(!opus->contracts[i].present) continue;
        show_opus_contract_info(&opus->contracts[i], text);
        calypso_add_numbered_page(view, "Contract", i + 1, text);
    }
    for(int i = 0; i < card->events_count; i++) {
        show_opus_event_info(&opus->events[i], opus->contracts, text);
        calypso_add_numbered_page(view, "Event", i + 1, text);
    }
}

static void calypso_show_ravkav(const CalypsoContext* card, View* view, FuriString* text) {
    const RavKavCardData* ravkav = card->ravkav;
    metroflip_card_view_set_title(view, "RavKav");

    if(card->card_number != 0) {
        furi_string_cat_printf(text, "Number: %u\n", card->card_number);
    } else {
        furi_string_cat(text, "Anonymous Rav-Kav\n");
    }
    for(int i = 0; i < RAVKAV_CONTRACT_COUNT; i++) {
        if(ravkav->contracts[i].present) show_ravkav_balance(&ravkav->contracts[i], text);
    }
    show_ravkav_environment_info(&ravkav->environment, text);
    calypso_add_page(view, "Environment", text);

    for(int i = 0; i < RAVKAV_CONTRACT_COUNT; i++) {
        if(!ravkav->contracts[i].present) continue;
        show_ravkav_contract_info(&ravkav->contracts[i], text);
        calypso_add_numbered_page(view, "Contract", i + 1, text);
    }
    for(int i = 0; i < card->events_count; i++) {
        show_ravkav_event_info(&ravkav->events[i], ravkav->contracts, text);
        calypso_add_numbered_page(view, "Event", i + 1, text);
    }
}

static void gtt_cat_date(FuriString* text, const char* label, const DateTime* date) {
    furi_string_cat_printf(
        text,
        "*%s: %02u/%02u/%04u %02u:%02u\n",
        label,
        date->day,
        date->month,
        date->year,
        date->hour,
        date->minute);
}

static void calypso_show_gtt(const CalypsoContext* card, View* view, FuriString* text) {
    const GttCardData* gtt = card->gtt;
    metroflip_card_view_set_title(view, "BIP GTT");

    furi_string_cat_printf(
        text,
        "Number: %u\nNetwork: BIP Piemonte\nHolder: %s\n",
        card->card_number,
        gtt->personalised ? "Personalised" : "Anonymous");
    calypso_add_page(view, "Card Info", text);

    for(int i = 0; i < GTT_CONTRACT_COUNT; i++) {
        const GttCardContract* contract = &gtt->contracts[i];
        if(!contract->present) continue;
        gtt_cat_date(text, "Loaded", &contract->date);
        furi_string_cat_printf(
            text, "Type: %02X\nCode: %04X\n", contract->type, contract->code);
        calypso_add_numbered_page(view, "Contract", i + 1, text);
    }

    for(int i = 0; i < GTT_EVENT_COUNT; i++) {
        const GttCardEvent* event = &gtt->events[i];
        if(!event->present) continue;
        gtt_cat_date(text, "Date", &event->date);

        int used = 0;
        while(used < GTT_CONTRACT_COUNT && !(gtt->contracts[used].present &&
                                             gtt->contracts[used].id == event->contract_id)) {
            used++;
        }
        if(used < GTT_CONTRACT_COUNT) {
            furi_string_cat_printf(text, "Used: Contract %d\n", used + 1);
        } else {
            // An event can reference a contract that has since been replaced
            furi_string_cat(text, "Used: Unknown\n");
        }

        furi_string_cat_printf(text, "Code: %02X\n", event->code);
        calypso_add_numbered_page(view, "Trip", i + 1, text);
    }
}

/* How the networks without a function above are decoded. NULL: not at all */
static const CalypsoDecoder* calypso_get_decoder(const CalypsoContext* card) {
    switch(card->card_type) {
    case CALYPSO_CARD_MEXICO:
        return &mexico_decoder;
    case CALYPSO_CARD_MOBIB:
        return &mobib_decoder;
    case CALYPSO_CARD_PISA:
        return &pisa_decoder;
    case CALYPSO_CARD_VENEZIA:
        return &venezia_decoder;
    case CALYPSO_CARD_VIVA:
        return &viva_decoder;
    default:
        return card->country_num == 250 ? &intercode_decoder : NULL;
    }
}

static bool calypso_is_empty(const uint8_t* record) {
    for(size_t i = 0; i < CALYPSO_RECORD_SIZE; i++) {
        if(record[i] != 0) return false;
    }
    return true;
}

static void calypso_show_events(
    const CalypsoTicketing* card,
    const CalypsoDecoder* decoder,
    View* view,
    const char* name,
    const uint8_t (*events)[CALYPSO_RECORD_SIZE],
    size_t count,
    FuriString* text) {
    for(size_t i = 0; i < count; i++) {
        if(calypso_is_empty(events[i])) continue;
        decoder->event(card, events[i], text);
        if(!furi_string_empty(text)) calypso_add_numbered_page(view, name, i + 1, text);
    }
}

static void calypso_show_purse(
    const CalypsoTicketing* card,
    const char* currency,
    View* view,
    FuriString* text) {
    PurseEntry entry;
    if(purse_get_topup(card, &entry)) {
        ticketing_add_time(text, "Date", entry.minutes);
        purse_add_money(text, "Amount", currency, entry.amount);
        purse_add_money(text, "Balance", currency, entry.balance);
        calypso_add_page(view, "Last Top-up", text);
    }
    for(size_t i = 0; i < TICKETING_PAYMENT_COUNT; i++) {
        if(!purse_get_payment(card, i, &entry)) continue;
        ticketing_add_time(text, "Date", entry.minutes);
        // One that was cancelled gives the money back
        purse_add_money(
            text, entry.amount > 0 ? "Refund" : "Amount", currency, abs(entry.amount));
        purse_add_money(text, "Balance", currency, entry.balance);
        calypso_add_numbered_page(view, "Payment", i + 1, text);
    }
}

static void calypso_show_ticketing(const CalypsoContext* card, View* view, FuriString* text) {
    const CalypsoTicketing* ticketing = card->ticketing;
    const CalypsoDecoder* decoder = calypso_get_decoder(card);
    metroflip_card_view_set_title(
        view,
        decoder && card->card_type == CALYPSO_CARD_UNKNOWN ? "French Card" :
                                                             get_network_string(card->card_type));

    if(!decoder) {
        purse_add_balance(text, ticketing, "");
        if(card->card_number) furi_string_cat_printf(text, "Number: %u\n", card->card_number);
        furi_string_cat_printf(
            text,
            "Country: %s\nNetwork: %d\n",
            get_country_string(card->country_num),
            card->network_num);
        calypso_add_page(view, "Card Info", text);
        calypso_show_purse(ticketing, "", view, text);
        return;
    }

    decoder->card(ticketing, text);
    calypso_add_page(view, "Card Info", text);
    if(decoder->currency) calypso_show_purse(ticketing, decoder->currency, view, text);

    for(size_t i = 0; decoder->contract && i < TICKETING_CONTRACT_COUNT; i++) {
        if(calypso_is_empty(ticketing->contracts[i])) continue;
        decoder->contract(ticketing, i, text);
        if(!furi_string_empty(text)) calypso_add_numbered_page(view, "Contract", i + 1, text);
    }
    calypso_show_events(
        ticketing, decoder, view, "Event", ticketing->events, TICKETING_EVENT_COUNT, text);
    if(decoder == &intercode_decoder) {
        calypso_show_events(
            ticketing,
            decoder,
            view,
            "Special Ev.",
            ticketing->special_events,
            TICKETING_SPECIAL_EVENT_COUNT,
            text);
    }
}

/* Build and show the card view from the parsed card data in
 * app->calypso_context. Must run on the main thread (called from on_enter
 * in file-replay mode or from the PollerSuccess handler in live mode). */
static void calypso_display_card_view(Metroflip* app) {
    const CalypsoContext* card = app->calypso_context;
    if(!card) return;

    View* view = metroflip_card_view_alloc(app);
    FuriString* text = furi_string_alloc();

    switch(card->card_type) {
    case CALYPSO_CARD_NAVIGO:
        calypso_show_navigo(card, view, text);
        break;
    case CALYPSO_CARD_OPUS:
        calypso_show_opus(card, view, text);
        break;
    case CALYPSO_CARD_RAVKAV:
        calypso_show_ravkav(card, view, text);
        break;
    case CALYPSO_CARD_GTT:
        calypso_show_gtt(card, view, text);
        break;
    default:
        calypso_show_ticketing(card, view, text);
        break;
    }

    furi_string_free(text);

    /* Buttons: OK saves a live read, deletes a loaded file */
    if(app->data_loaded) {
        metroflip_card_view_set_delete(view, true);
    } else {
        metroflip_card_view_set_save(view, true);
    }

    metroflip_card_view_show(app);
}

/* ── Card reading ── */

static void calypso_read_navigo(CalypsoReader* reader, CalypsoContext* card) {
    NavigoCardData* navigo = malloc(sizeof(NavigoCardData));
    card->navigo = navigo;
    navigo->environment.country_num = card->country_num;
    navigo->environment.network_num = card->network_num;
    parse_navigo_environment(reader->record, navigo);

    if(calypso_select(reader, CalypsoFileContracts) != CalypsoStatusOk) return;
    for(size_t i = 0; i < NAVIGO_CONTRACT_COUNT; i++) {
        if(calypso_read(reader, CalypsoFileContracts, i + 1) != CalypsoStatusOk) break;
        if(calypso_get_bits(reader->record, 0, 20) == 0) break; // empty bitmap: no contract
        parse_navigo_contract(reader->record, &navigo->contracts[i]);
    }

    // Remaining tickets on Navigo Easy
    if(calypso_select(reader, CalypsoFileCounters) != CalypsoStatusOk) return;
    if(calypso_read(reader, CalypsoFileCounters, 1) != CalypsoStatusOk) return;
    parse_navigo_counters(reader->record, navigo);

    if(calypso_select(reader, CalypsoFileEvents) != CalypsoStatusOk) return;
    for(size_t i = 0; i < NAVIGO_EVENT_COUNT; i++) {
        if(calypso_read(reader, CalypsoFileEvents, i + 1) != CalypsoStatusOk) break;
        parse_navigo_event(reader->record, &navigo->events[i]);
        if(navigo->events[i].used_contract > 0) card->events_count++;
    }

    if(calypso_select(reader, CalypsoFileSpecialEvents) != CalypsoStatusOk) return;
    for(size_t i = 0; i < NAVIGO_EVENT_COUNT; i++) {
        if(calypso_read(reader, CalypsoFileSpecialEvents, i + 1) != CalypsoStatusOk) break;
        if(calypso_get_bits(reader->record, 0, 14) == 0) break; // no date: no event
        parse_navigo_special_event(reader->record, &navigo->special_events[i]);
        card->special_events_count++;
    }
}

static void calypso_read_opus(CalypsoReader* reader, CalypsoContext* card) {
    OpusCardData* opus = malloc(sizeof(OpusCardData));
    card->opus = opus;
    opus->environment.country_num = card->country_num;
    opus->environment.network_num = card->network_num;
    parse_opus_environment(reader->record, opus);

    if(calypso_select(reader, CalypsoFileContracts) != CalypsoStatusOk) return;
    for(size_t i = 0; i < OPUS_CONTRACT_COUNT; i++) {
        if(calypso_read(reader, CalypsoFileContracts, i + 1) != CalypsoStatusOk) break;
        if(calypso_get_bits(reader->record, 0, 7) == 0) break; // empty bitmap: no contract
        parse_opus_contract(reader->record, &opus->contracts[i]);
    }

    if(calypso_select(reader, CalypsoFileEvents) != CalypsoStatusOk) return;
    for(size_t i = 0; i < OPUS_EVENT_COUNT; i++) {
        if(calypso_read(reader, CalypsoFileEvents, i + 1) != CalypsoStatusOk) break;
        parse_opus_event(reader->record, &opus->events[i]);
        if(opus->events[i].used_contract > 0) card->events_count++;
    }
}

static void calypso_read_ravkav(CalypsoReader* reader, CalypsoContext* card) {
    RavKavCardData* ravkav = malloc(sizeof(RavKavCardData));
    card->ravkav = ravkav;
    parse_ravkav_environment(reader->record, &ravkav->environment);

    // One counter per contract. They are together in a file, and the first ones also have their own
    int counters[RAVKAV_CONTRACT_COUNT];
    CalypsoStatus status = calypso_select(reader, CalypsoFileCounters);
    if(status == CalypsoStatusOk) status = calypso_read(reader, CalypsoFileCounters, 1);
    bool together = status == CalypsoStatusOk;
    for(size_t i = 0; i < RAVKAV_CONTRACT_COUNT; i++) {
        counters[i] = together ? (int)calypso_get_bits(reader->record, i * 24, 24) : -1;
    }
    for(size_t i = 0; !together && i < 4 && status != CalypsoStatusLost; i++) {
        CalypsoFile file = CalypsoFileCounter1 + i;
        status = calypso_select(reader, file);
        if(status == CalypsoStatusOk) status = calypso_read(reader, file, 1);
        if(status == CalypsoStatusOk) counters[i] = calypso_get_bits(reader->record, 0, 24);
    }
    if(status == CalypsoStatusLost) return;

    // There are up to 8 contracts and 6 events, depending on the card
    status = calypso_select(reader, CalypsoFileContracts);
    for(size_t i = 0; status == CalypsoStatusOk && i < RAVKAV_CONTRACT_COUNT; i++) {
        status = calypso_read(reader, CalypsoFileContracts, i + 1);
        if(status != CalypsoStatusOk) break;
        parse_ravkav_contract(reader->record, counters[i], &ravkav->contracts[i]);
    }
    if(status == CalypsoStatusLost) return;

    status = calypso_select(reader, CalypsoFileEvents);
    for(size_t i = 0; status == CalypsoStatusOk && i < RAVKAV_EVENT_COUNT; i++) {
        status = calypso_read(reader, CalypsoFileEvents, i + 1);
        if(status != CalypsoStatusOk || calypso_get_bits(reader->record, 3, 8) == 0) break;
        parse_ravkav_event(reader->record, &ravkav->events[i]);
        card->events_count++;
    }
}

/* Read the records of a file, up to the first one that is missing. Returns how many there are */
static size_t calypso_read_records(
    CalypsoReader* reader,
    CalypsoFile file,
    uint8_t (*records)[CALYPSO_RECORD_SIZE],
    size_t max,
    CalypsoStatus* status) {
    size_t count = 0;
    if(*status == CalypsoStatusLost) return 0;
    *status = calypso_select(reader, file);
    while(*status == CalypsoStatusOk && count < max) {
        *status = calypso_read(reader, file, count + 1);
        if(*status == CalypsoStatusOk) memcpy(records[count++], reader->record, CALYPSO_RECORD_SIZE);
    }
    return count;
}

/* The ways to a directory that is not the one of the tickets. A card may know only one of them */
typedef enum {
    CalypsoWayFromHere,
    CalypsoWayFromTop,
    CalypsoWayByName, // the one of the application, whose files are then read by their short numbers
    CalypsoWayNum,
} CalypsoWay;

/* Returns false if the files can not be there */
static bool calypso_go_to(CalypsoReader* reader, CalypsoFile directory, CalypsoWay way) {
    reader->short_numbers = false;
    switch(way) {
    case CalypsoWayFromHere:
        // Not all cards find the directory, but they may still find its files
        return calypso_select(reader, directory) != CalypsoStatusLost;
    case CalypsoWayFromTop:
        return directory != CalypsoFileMaster &&
               calypso_select(reader, CalypsoFileMaster) == CalypsoStatusOk &&
               calypso_select(reader, directory) == CalypsoStatusOk;
    default:
        if(calypso_select_name(
               reader, directory == CalypsoFileMaster ? "3MTR.ICA" : "0ETP.ICA") !=
           CalypsoStatusOk) {
            return false;
        }
        reader->class_byte = 0x00;
        reader->short_numbers = true;
        return true;
    }
}

/* Read what is in another directory: the logs of the purse, or the serial number */
static void calypso_read_elsewhere(
    CalypsoReader* reader,
    CalypsoFile directory,
    CalypsoTicketing* data) {
    size_t count = 0;
    for(CalypsoWay way = 0; way < CalypsoWayNum && count == 0 && !reader->is_lost; way++) {
        if(!calypso_go_to(reader, directory, way)) continue;

        CalypsoStatus status = CalypsoStatusOk;
        if(directory == CalypsoFilePurse) {
            count = calypso_read_records(reader, CalypsoFilePurseTopup, &data->topup, 1, &status);
            count += calypso_read_records(
                reader,
                CalypsoFilePursePayments,
                data->payments,
                TICKETING_PAYMENT_COUNT,
                &status);
        } else {
            count = calypso_read_records(reader, CalypsoFileIcc, &data->icc, 1, &status);
        }
        if(!reader->poller) break; // a saved file has it or not
    }
}

/* All other networks: read all the ticketing files as they are. They are decoded when they are shown,
 * and a saved file has everything that is needed to write a parser later. Only a card that is gone
 * stops this, files and records may be missing. */
static void calypso_read_ticketing(CalypsoReader* reader, CalypsoContext* card) {
    CalypsoTicketing* data = malloc(sizeof(CalypsoTicketing));
    card->ticketing = data;
    memcpy(data->icc, card->icc, sizeof(data->icc));
    memcpy(data->environment, reader->record, sizeof(data->environment));

    const CalypsoDecoder* decoder = calypso_get_decoder(card);
    CalypsoStatus status = CalypsoStatusOk;
    if(!decoder || card->card_type == CALYPSO_CARD_PISA) {
        status = calypso_read(reader, CalypsoFileEnvironment, 2);
        if(status == CalypsoStatusOk) {
            memcpy(data->second_environment, reader->record, sizeof(data->second_environment));
        }
    }
    calypso_read_records(reader, CalypsoFileContractList, &data->contract_list, 1, &status);
    size_t count = calypso_read_records(
        reader, CalypsoFileContracts, data->contracts, TICKETING_CONTRACT_COUNT, &status);
    if(card->card_type != CALYPSO_CARD_MOBIB) {
        calypso_read_records(
            reader,
            CalypsoFileMoreContracts,
            &data->contracts[count],
            TICKETING_CONTRACT_COUNT - count,
            &status);
    }

    // One counter per contract, together in a file or each in its own
    uint8_t counters[1][CALYPSO_RECORD_SIZE];
    bool together = calypso_read_records(reader, CalypsoFileCounters, counters, 1, &status);
    for(size_t i = 0; i < TICKETING_COUNTER_COUNT; i++) {
        bool found = together || calypso_read_records(
                                     reader, CalypsoFileCounter1 + i, counters, 1, &status);
        data->counters[i] = found ? (int)calypso_get_bits(counters[0], together ? i * 24 : 0, 24) :
                                    -1;
    }

    // A Mobib that is read by short numbers has its events in another file
    size_t events = 0;
    if(card->card_type == CALYPSO_CARD_MOBIB && (reader->short_numbers || !reader->poller)) {
        events = calypso_read_records(
            reader, CalypsoFileMobibEvents, data->events, TICKETING_EVENT_COUNT, &status);
    }
    if(events == 0) {
        calypso_read_records(
            reader, CalypsoFileEvents, data->events, TICKETING_EVENT_COUNT, &status);
    }
    calypso_read_records(
        reader,
        CalypsoFileSpecialEvents,
        data->special_events,
        TICKETING_SPECIAL_EVENT_COUNT,
        &status);

    if(!decoder || decoder->currency) calypso_read_elsewhere(reader, CalypsoFilePurse, data);

    // A card that was selected by its name does not have the serial number next to the tickets
    if(reader->poller && calypso_is_empty(data->icc)) {
        calypso_read_elsewhere(reader, CalypsoFileMaster, data);
        card->card_number = calypso_get_bits(data->icc, 128, 32);
    }
}

/* Unix time of 01:00 UTC on the last Sunday of a 31-day month, when EU
 * summer time starts (March) or ends (October) */
static uint32_t gtt_eu_dst_switch(uint16_t year, uint8_t month) {
    DateTime last_day = {.hour = 1, .day = 31, .month = month, .year = year};
    uint32_t timestamp = datetime_datetime_to_timestamp(&last_day);
    uint32_t weekday = (timestamp / 86400 + 4) % 7; // 1970-01-01 was a Thursday, 0 = Sunday
    return timestamp - weekday * 86400;
}

/* The card counts in Italian standard time (CET, UTC+1) all year round, so
 * add an hour while EU summer time is in effect to get the local time */
static void gtt_minutes_to_datetime(uint32_t minutes, DateTime* dt) {
    uint32_t local = GTT_EPOCH + minutes * 60;
    uint32_t utc = local - 3600;
    datetime_timestamp_to_datetime(local, dt);
    if(utc >= gtt_eu_dst_switch(dt->year, 3) && utc < gtt_eu_dst_switch(dt->year, 10)) {
        local += 3600;
    }
    datetime_timestamp_to_datetime(local, dt);
}

static uint32_t gtt_get_u24(const uint8_t* data) {
    return (data[0] << 16) | (data[1] << 8) | data[2];
}

/* BIP Piemonte (GTT): read contracts and events. Only the timestamps are
 * confirmed; see api/calypso/transit/gtt_i.h. */
static void calypso_read_gtt(CalypsoReader* reader, CalypsoContext* card) {
    GttCardData* gtt = malloc(sizeof(GttCardData));
    card->gtt = gtt;
    const uint8_t* record = reader->record;

    // Personalised cards hold the codice fiscale (16 ASCII characters) in
    // bytes 12-27 of the environment. It is never displayed.
    gtt->personalised = true;
    for(size_t i = 12; i < 28; i++) {
        uint8_t c = record[i];
        if(!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z'))) gtt->personalised = false;
    }

    CalypsoStatus status = calypso_select(reader, CalypsoFileContracts);
    for(uint8_t i = 0; status == CalypsoStatusOk && i < GTT_CONTRACT_COUNT; i++) {
        status = calypso_read(reader, CalypsoFileContracts, i + 1);
        uint32_t minutes = gtt_get_u24(&record[16]);
        if(status != CalypsoStatusOk || minutes == 0) continue; // empty slot

        GttCardContract* contract = &gtt->contracts[i];
        contract->present = true;
        contract->type = record[0];
        contract->code = (record[4] << 8) | record[5];
        contract->id = gtt_get_u24(&record[6]);
        gtt_minutes_to_datetime(minutes, &contract->date);
    }
    if(status == CalypsoStatusLost) return;

    status = calypso_select(reader, CalypsoFileEvents);
    for(uint8_t i = 0; status == CalypsoStatusOk && i < GTT_EVENT_COUNT; i++) {
        status = calypso_read(reader, CalypsoFileEvents, i + 1);
        uint32_t minutes = gtt_get_u24(&record[6]);
        if(status != CalypsoStatusOk || minutes == 0) continue; // empty slot

        GttCardEvent* event = &gtt->events[i];
        event->present = true;
        event->contract_id = gtt_get_u24(&record[2]);
        event->code = record[11];
        gtt_minutes_to_datetime(minutes, &event->date);
    }
}

/* Read the serial number, then the environment, which is left in reader->record */
static CalypsoStatus calypso_read_environment(CalypsoReader* reader, CalypsoContext* card) {
    // Paper and anonymous Navigo tickets have no ICC file; that is NOT fatal -
    // the serial stays unknown (0) and the ticketing files hold the real data.
    CalypsoStatus status = calypso_select(reader, CalypsoFileIcc);
    if(status == CalypsoStatusOk) status = calypso_read(reader, CalypsoFileIcc, 1);
    if(status == CalypsoStatusLost) return status;
    if(status == CalypsoStatusOk) {
        memcpy(card->icc, reader->record, sizeof(card->icc));
        card->card_number = calypso_get_bits(reader->record, 128, 32);
    }

    // Cards selected via the full Navigo AID are already inside the ticketing DF
    // and do not find it from there; that is NOT fatal either, as the files that
    // are read next select fine from the current DF.
    status = calypso_select(reader, CalypsoFileTicketing);
    if(status == CalypsoStatusLost) return status;

    status = calypso_select(reader, CalypsoFileEnvironment);
    if(status != CalypsoStatusOk) return status;
    return calypso_read(reader, CalypsoFileEnvironment, 1);
}

/* Select the application by its standard name, then read the files by their short numbers, or else
 * select them from there. Metrodroid reads all Calypso cards like this. */
static CalypsoStatus calypso_read_named(CalypsoReader* reader, CalypsoContext* card) {
    CalypsoStatus status = CalypsoStatusMissing;
    for(size_t i = 0;
        i < COUNT_OF(calypso_application_names) && status == CalypsoStatusMissing;
        i++) {
        status = calypso_select_name(reader, calypso_application_names[i]);
        if(status != CalypsoStatusOk) continue;

        reader->class_byte = 0x00;
        reader->select_mode = 0x00;
        reader->short_numbers = true;
        status = calypso_read_environment(reader, card);
        if(status == CalypsoStatusMissing) {
            reader->short_numbers = false;
            status = calypso_read_environment(reader, card);
        }
    }
    return status;
}

/* The networks whose environment starts in a way of its own: at this bit are these ones */
static const struct {
    uint8_t position;
    uint8_t length;
    uint32_t bits;
    CALYPSO_CARD_TYPE card_type;
} calypso_environments[] = {
    {3, 12, 0x376, CALYPSO_CARD_RAVKAV}, // the country, after a shorter version number
    {4, 12, 0x484, CALYPSO_CARD_MEXICO},
    {5, 24, 0x380100, CALYPSO_CARD_PISA},
    {0, 32, 0x7D0, CALYPSO_CARD_VENEZIA},
};

/* Read the card far enough to tell its network. The environment is left in reader->record. */
static CalypsoStatus calypso_identify_card(CalypsoReader* reader, CalypsoContext* card) {
    // Try selecting the Calypso application by AID first (must be the first command
    // sent to the card - a prior failed command can corrupt card session state).
    // The RID alone works for most cards, new Navigo variants want the full AID.
    if(reader->poller &&
       (calypso_exchange(reader, calypso_aid_select, sizeof(calypso_aid_select)) ==
            CalypsoStatusOk ||
        calypso_exchange(reader, calypso_navigo_aid_select, sizeof(calypso_navigo_aid_select)) ==
            CalypsoStatusOk)) {
        FURI_LOG_I(TAG, "AID selected, using ISO 7816 mode");
        reader->class_byte = 0x00;
        reader->select_mode = 0x09; // P1: select from current DF
    }

    CalypsoStatus status = calypso_read_environment(reader, card);
    if(reader->poller && status == CalypsoStatusMissing) {
        status = calypso_read_named(reader, card);
    }
    if(status != CalypsoStatusOk) return status;

    card->country_num = calypso_get_digits(reader->record, 13, 3);
    card->network_num = calypso_get_digits(reader->record, 25, 3);
    card->card_type = guess_card_type(card->country_num, card->network_num);
    if(card->country_num == 250) return CalypsoStatusOk;
    for(size_t i = 0;
        i < COUNT_OF(calypso_environments) && card->card_type == CALYPSO_CARD_UNKNOWN;
        i++) {
        if(calypso_get_bits(
               reader->record, calypso_environments[i].position, calypso_environments[i].length) ==
           calypso_environments[i].bits) {
            card->card_type = calypso_environments[i].card_type;
        }
    }

    // BIP Piemonte stores the country (0x0380, Italy) in ICC bytes 20-21; its
    // environment does not follow the Intercode layout.
    bool icc_italy = card->icc[20] == 0x03 && card->icc[21] == 0x80;
    if(card->card_type == CALYPSO_CARD_UNKNOWN && icc_italy) {
        // The ICC country code says Italy, not GTT specifically. Only claim
        // Turin's layout when the standard parse came up blank, so another
        // Italian Calypso network is never decoded with the wrong byte offsets.
        card->card_type = CALYPSO_CARD_GTT;
        card->country_num = 380;
    }
    return CalypsoStatusOk;
}

/* Run the full Calypso read/parse flow. In live mode (poller != NULL) APDUs
 * are exchanged with the card; in file-replay mode every send is skipped and
 * the records are read back from the saved file instead. On success the parsed
 * card is stored in app->calypso_context. Runs on the poller thread in live
 * mode, so it must never touch the UI. Returns the event that says how it went. */
static enum MetroflipCustomEvent calypso_read_card(Metroflip* app, Iso14443_4bPoller* poller) {
    CalypsoReader reader = {.app = app, .poller = poller, .class_byte = 0x94};

    if(poller) {
        nfc_device_set_data(
            app->nfc_device, NfcProtocolIso14443_4b, nfc_poller_get_data(app->poller));
        furi_string_reset(app->calypso_file_data);
        reader.tx_buffer = bit_buffer_alloc(CALYPSO_TX_BUFFER_SIZE);
        reader.rx_buffer = bit_buffer_alloc(CALYPSO_RX_BUFFER_SIZE);
    } else {
        reader.file = flipper_format_buffered_file_alloc(furi_record_open(RECORD_STORAGE));
        if(!flipper_format_buffered_file_open_existing(reader.file, app->delete_file_path)) {
            FURI_LOG_E(TAG, "Failed to open %s", app->delete_file_path);
        }
    }

    CalypsoContext* card = malloc(sizeof(CalypsoContext));
    CalypsoStatus status = calypso_identify_card(&reader, card);
    if(status == CalypsoStatusOk) {
        switch(card->card_type) {
        case CALYPSO_CARD_NAVIGO:
            calypso_read_navigo(&reader, card);
            break;
        case CALYPSO_CARD_OPUS:
            calypso_read_opus(&reader, card);
            break;
        case CALYPSO_CARD_GTT:
            calypso_read_gtt(&reader, card);
            break;
        case CALYPSO_CARD_RAVKAV:
            calypso_read_ravkav(&reader, card);
            break;
        default:
            calypso_read_ticketing(&reader, card);
            break;
        }
    }

    enum MetroflipCustomEvent event = MetroflipCustomEventPollerSuccess;
    if(reader.is_lost &&
       !chip_is_stuck(&calypso_retry, furi_string_size(app->calypso_file_data))) {
        event = MetroflipCustomEventPollerFail; // read it again
    } else if(status != CalypsoStatusOk) {
        event = MetroflipCustomEventPollerFileNotFound;
    }
    if(event == MetroflipCustomEventPollerSuccess) {
        app->calypso_context = card;
    } else {
        free(card->data);
        free(card);
    }

    if(poller) {
        bit_buffer_free(reader.tx_buffer);
        bit_buffer_free(reader.rx_buffer);
    } else {
        flipper_format_buffered_file_close(reader.file);
        flipper_format_free(reader.file);
        furi_record_close(RECORD_STORAGE);
    }

    return event;
}

static NfcCommand calypso_poller_callback(NfcGenericEvent event, void* context) {
    furi_assert(event.protocol == NfcProtocolIso14443_4b);
    Metroflip* app = context;
    const Iso14443_4bPollerEvent* iso14443_4b_event = event.event_data;

    if(iso14443_4b_event->type == Iso14443_4bPollerEventTypeReady) {
        /* Parse on the poller thread, then hand off to the main thread:
         * the UI must never be built from here. */
        view_dispatcher_send_custom_event(
            app->view_dispatcher, calypso_read_card(app, event.instance));
        return NfcCommandStop;
    }

    return NfcCommandContinue;
}

static void calypso_start_poller(Metroflip* app) {
    app->poller = nfc_poller_alloc(app->nfc, NfcProtocolIso14443_4b);
    nfc_poller_start(app->poller, calypso_poller_callback, app);
    metroflip_app_blink_start(app);
}

static void calypso_stop_poller(Metroflip* app) {
    if(app->poller && !app->data_loaded) {
        nfc_poller_stop(app->poller);
        nfc_poller_free(app->poller);
        app->poller = NULL;
    }
    metroflip_app_blink_stop(app);
}

static void calypso_on_enter(Metroflip* app) {
    dolphin_deed(DolphinDeedNfcRead);

    if(app->data_loaded) {
        /* File replay: parse synchronously from the saved file - no poller. */
        if(calypso_read_card(app, NULL) == MetroflipCustomEventPollerSuccess) {
            calypso_display_card_view(app);
        } else {
            FURI_LOG_E(TAG, "Failed to parse saved file: %s", app->delete_file_path);
            Widget* widget = app->widget;
            widget_add_text_scroll_element(
                widget, 0, 0, 128, 64, "\e#Error\nFailed to parse\nsaved file.");
            widget_add_button_element(
                widget, GuiButtonTypeRight, "Exit", metroflip_exit_widget_callback, app);
            view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewWidget);
        }
    } else {
        Popup* popup = app->popup;
        popup_set_header(popup, "Apply\n card to\nthe back", 68, 30, AlignLeft, AlignTop);
        popup_set_icon(popup, 0, 3, &I_RFIDDolphinReceive_97x61);
        view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewPopup);

        calypso_retry = (ChipRetry){0};
        calypso_start_poller(app);
    }
}

static bool calypso_on_event(Metroflip* app, SceneManagerEvent event) {
    if(event.type == SceneManagerEventTypeBack) {
        furi_string_reset(app->calypso_file_data);
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, MetroflipSceneStart);
        return true;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case MetroflipCustomEventPollerSuccess:
        /* Live read finished on the poller thread (NfcCommandStop was
         * returned) - tear the poller down and build the card view from
         * the main thread. */
        calypso_stop_poller(app);
        calypso_display_card_view(app);
        return true;
    case MetroflipCustomEventPollerFail:
        /* The card was moved. A stopped poller has to be started again for the next attempt */
        calypso_stop_poller(app);
        popup_set_header(
            app->popup, "Read failed.\nHold card\nsteady...", 68, 30, AlignLeft, AlignTop);
        calypso_start_poller(app);
        return true;
    case MetroflipCustomEventPollerFileNotFound:
        /* The card has answered, but it is another one */
        calypso_stop_poller(app);
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventWrongCard);
        return true;
    default:
        return false;
    }
}

static void calypso_on_exit(Metroflip* app) {
    widget_reset(app->widget);
    popup_reset(app->popup);
    calypso_stop_poller(app);

    if(app->calypso_context) {
        free(app->calypso_context->data);
        free(app->calypso_context);
        app->calypso_context = NULL;
    }
}

/* Actual implementation of app<>plugin interface */
static const MetroflipPlugin calypso_plugin = {
    .card_name = "Calypso",
    .plugin_on_enter = calypso_on_enter,
    .plugin_on_event = calypso_on_event,
    .plugin_on_exit = calypso_on_exit,

};

/* Plugin descriptor to comply with basic plugin specification */
static const FlipperAppPluginDescriptor calypso_plugin_descriptor = {
    .appid = METROFLIP_SUPPORTED_CARD_PLUGIN_APP_ID,
    .ep_api_version = METROFLIP_SUPPORTED_CARD_PLUGIN_API_VERSION,
    .entry_point = &calypso_plugin,
};

/* Plugin entry point - must return a pointer to const descriptor  */
const FlipperAppPluginDescriptor* calypso_plugin_ep(void) {
    return &calypso_plugin_descriptor;
}
