/* OV-chipkaart, the card of all public transport in the Netherlands, and the card of the Gautrain
 * in South Africa, which is made nearly the same way (both MIFARE Classic 4K).
 *
 * Based on Metrodroid (GPLv3+), Copyright 2012 Wilbert Duijvenvoorde and Eric Butler, 2018 Michael
 * Farrell and 2018-2019 Google. */
#include "common/card_plugin.h"
#include "common/card_file.h"

#include <nfc/protocols/mf_classic/mf_classic.h>

// Most data is made of a bit for each field, which tells if it is there, and then the fields
#define OVC_FIELDS_MAX 28

#define OVC_RECORDS      28
#define OVC_RECORD_SIZE  32
#define OVC_PRODUCTS     15
#define OVC_PRODUCT_SIZE 48

enum {
    OvcTypeSale = 0,
    OvcTypeCheckIn = 1,
    OvcTypeCheckOut = 2,
    OvcTypeOther = 3,
    OvcTypeTransfer = 6,
    OvcTypeBlocked = 7,
    OvcTypeShown = 0xFF, // no type of the card: it was shown together with another record
};

typedef struct {
    uint32_t time; // in minutes since 1997
    uint32_t id;
    uint16_t company;
    uint16_t station;
    uint16_t vehicle;
    uint16_t cents;
    uint8_t type;
} OvcRecord;

static bool is_gautrain;

static bool ovc_is_read(const MfClassicData* data, uint8_t sector) {
    return mf_classic_is_block_read(data, mf_classic_get_first_block_num_of_sector(sector));
}

// An empty file if one of the blocks could not be read
static CardFile
    ovc_get_blocks(const MfClassicData* data, uint8_t sector, uint8_t block, size_t size) {
    block += mf_classic_get_first_block_num_of_sector(sector);
    for(size_t i = 0; i * MF_CLASSIC_BLOCK_SIZE < size; i++) {
        if(!mf_classic_is_block_read(data, block + i)) return (CardFile){NULL, 0};
    }
    return (CardFile){data->block[block].data, size};
}

/* Read the fields that are there, the others are 0. Returns the bits that tell which ones are.
 * `position` goes to the end of the fields */
static uint32_t ovc_read_fields(
    CardFile file,
    size_t* position,
    size_t skip, // between the bits and the fields
    const uint8_t* lengths,
    size_t count,
    uint32_t* fields) {
    uint32_t bits = card_file_get_bits(file, *position, count);
    uint32_t found = 0;
    *position += count + skip;
    for(size_t i = 0; i < count; i++) {
        fields[i] = 0;
        // The Gautrain has these bits in the other order
        if((bits >> (is_gautrain ? count - 1 - i : i) & 1) == 0) continue;
        found |= 1 << i;
        fields[i] = card_file_get_bits(file, *position, lengths[i]);
        *position += lengths[i];
    }
    return found;
}

static bool ovc_read_record(CardFile file, OvcRecord* record) {
    enum {
        Type = 2,
        Company = 4,
        Id = 6,
        Station = 8,
        Vehicle = 14,
        Price = 23,
    };
    static const uint8_t lengths[OVC_FIELDS_MAX] = {8,  24, 7, 8,  16, 8,  24, 8, 16, 8,
                                                    24, 8,  8, 8,  16, 8,  5,  8, 8,  8,
                                                    16, 8,  8, 16, 13, 10, 8,  0};
    // The fields that no card had so far. With one of these the rest can not be trusted
    const uint32_t unknown_fields = 0x6EBAA9;

    uint32_t fields[OVC_FIELDS_MAX];
    size_t position = 0;
    uint32_t bits = ovc_read_fields(file, &position, 14 + 11, lengths, OVC_FIELDS_MAX, fields);
    if(bits == 0 || bits & unknown_fields) return false;

    record->time = card_file_get_minutes(file, OVC_FIELDS_MAX);
    record->type = fields[Type];
    record->company = fields[Company];
    record->id = fields[Id];
    record->station = fields[Station];
    record->vehicle = fields[Vehicle];
    record->cents = fields[Price];
    if(is_gautrain && bits & (1 << Type)) {
        record->type = fields[Type] == 0x29 ? OvcTypeCheckIn :
                       fields[Type] == 0x2A ? OvcTypeCheckOut :
                                              OvcTypeOther;
    }
    return true;
}

/* Some records are there twice, and one of them may have lost its station. The records of the sales
 * have numbers of their own */
static bool ovc_is_known(OvcRecord* records, size_t count, const OvcRecord* record) {
    for(size_t i = 0; i < count; i++) {
        OvcRecord* known = &records[i];
        if(record->type == OvcTypeSale || known->type != record->type || known->id != record->id) {
            continue;
        }
        // Nobody knows if this number is really another one for each record of the Gautrain
        if(is_gautrain && known->time != record->time) continue;
        if(known->station == 0 && record->station != 0) *known = *record;
        return true;
    }
    return false;
}

// The last one first
static void ovc_sort_records(OvcRecord* records, size_t count) {
    for(size_t i = 1; i < count; i++) {
        OvcRecord record = records[i];
        size_t place = i;
        for(; place > 0; place--) {
            const OvcRecord* other = &records[place - 1];
            if(other->time > record.time ||
               (other->time == record.time && other->id > record.id)) {
                break;
            }
            records[place] = *other;
        }
        records[place] = record;
    }
}

static bool ovc_is_same_trip(const OvcRecord* in, const OvcRecord* out) {
    if(in->type != OvcTypeCheckIn || out->type != OvcTypeCheckOut || in->company != out->company) {
        return false;
    }
    uint32_t first_day = in->time / MINUTES_PER_DAY;
    uint32_t last_day = out->time / MINUTES_PER_DAY;
    // The day of the trains ends at 4 in the morning
    return first_day == last_day || (first_day + 1 == last_day &&
                                     (in->company != 4 || out->time % MINUTES_PER_DAY < 4 * 60));
}

static void ovc_add_money(View* view, uint8_t page, const char* label, int32_t amount) {
    if(is_gautrain) {
        card_add_money(view, page, label, "R", amount * 10); // these are tenths of a rand
    } else {
        card_add_money(view, page, label, " EUR", amount);
    }
}

static const char* ovc_get_company_name(uint16_t company) {
    if(is_gautrain) return company == 1 ? "Gautrain" : NULL;
    static const char* const names[] = {
        [0] = "Translink",
        [1] = "Connexxion",
        [2] = "GVB",
        [3] = "HTM",
        [4] = "NS",
        [5] = "RET",
        [7] = "Veolia",
        [8] = "Arriva",
        [9] = "Syntus",
        [10] = "Qbuzz",
        [12] = "DUO",
        [25] = "Reseller",
        [44] = "DUO",
    };
    return company < COUNT_OF(names) ? names[company] : NULL;
}

static void ovc_add_company(View* view, uint8_t page, uint16_t company) {
    const char* name = ovc_get_company_name(company);
    if(name) {
        card_add(view, page, "Company", "%s", name);
    } else {
        card_add(view, page, "Company", "%u", company);
    }
}

// Each company has its own list, if any
static void ovc_add_station(View* view, uint8_t page, const char* label, const OvcRecord* record) {
    if(record->station == 0) return;
    char list[48];
    snprintf(
        list,
        sizeof(list),
        APP_ASSETS_PATH("ovc/%s%u.txt"),
        is_gautrain ? "gautrain" : "",
        record->company);
    card_add_station(view, page, label, list, record->station);
}

// `in` or `out` can be missing
static void
    ovc_show_trip(View* view, const OvcRecord* in, const OvcRecord* out, unsigned int number) {
    const OvcRecord* first = in ? in : out;
    char header[METROFLIP_CARD_VIEW_HEADER_LEN];
    const char* name = ovc_get_company_name(first->company);
    snprintf(header, sizeof(header), "Trip %u%s%s", number, name ? " - " : "", name ? name : "");
    uint8_t p = metroflip_card_view_add_page(view, header);
    if(name == NULL) ovc_add_company(view, p, first->company);

    if(in) {
        card_add_minutes(view, p, "Check-In", in->time, true);
        ovc_add_station(view, p, "From", in);
    }
    if(out) {
        card_add_minutes(view, p, "Check-Out", out->time, true);
        ovc_add_station(view, p, "To", out);
        ovc_add_money(view, p, "Fare", out->cents);
    } else if(!is_gautrain) {
        // What it costs without a check-out
        ovc_add_money(view, p, "Deposit", in->cents);
    }
    if(first->vehicle) card_add(view, p, "Vehicle", "%u", first->vehicle);
}

static void ovc_show_records(View* view, const MfClassicData* data) {
    OvcRecord* records = malloc(OVC_RECORDS * sizeof(OvcRecord));
    size_t count = 0;
    for(size_t i = 0; i < OVC_RECORDS; i++) {
        CardFile file = ovc_get_blocks(data, 35 + i / 7, i % 7 * 2, OVC_RECORD_SIZE);
        OvcRecord* record = &records[count];
        if(ovc_read_record(file, record) && !ovc_is_known(records, count, record)) count++;
    }
    ovc_sort_records(records, count);

    unsigned int trips = 0;
    for(size_t i = 0; i < count; i++) {
        const OvcRecord* record = &records[i];
        if(record->type == OvcTypeShown) continue;
        if(record->type == OvcTypeCheckIn) {
            ovc_show_trip(view, record, NULL, ++trips);
        } else if(record->type == OvcTypeCheckOut) {
            // The check-in is the one before. Something may have been bought in between
            size_t start = i + 1;
            while(start < count && records[start].type == OvcTypeSale)
                start++;
            bool has_start = start < count && ovc_is_same_trip(&records[start], record);
            ovc_show_trip(view, has_start ? &records[start] : NULL, record, ++trips);
            if(has_start) records[start].type = OvcTypeShown;
        } else {
            const char* header = record->type == OvcTypeSale     ? "Purchase" :
                                 record->type == OvcTypeTransfer ? "Transfer" :
                                 record->type == OvcTypeBlocked  ? "Card Blocked" :
                                                                   "Other";
            if(record->type == OvcTypeSale && record->cents) header = "Top-Up";
            if(record->type == OvcTypeSale && is_gautrain) header = "Ticket Machine";
            uint8_t p = metroflip_card_view_add_page(view, header);
            card_add_minutes(view, p, "When", record->time, true);
            if(record->cents) ovc_add_money(view, p, "Amount", record->cents);
            ovc_add_company(view, p, record->company);
            ovc_add_station(view, p, "At", record);
        }
    }
    free(records);
}

static const char* ovc_get_product_name(uint16_t product) {
    static const struct {
        uint16_t id;
        const char* name;
    } products[] = {
        {0x0005, "OV-Jaarkaart"},
        {0x0007, "OV-Bijkaart 1st class"},
        {0x0011, "NS-Business Card"},
        {0x0019, "Dal Voordeel"},
        {0x00AF, "Student week (2009)"},
        {0x00B0, "Student weekend (2009)"},
        {0x00B1, "Student week 40% (2009)"},
        {0x00B2, "Student weekend 40% (2009)"},
        {0x00C9, "Travel on credit 1st"},
        {0x00CA, "Travel on credit 2nd"},
        {0x00CE, "Dal Voordeel on credit"},
        {0x00E5, "On credit, 1st for a day"},
        {0x00E6, "On credit, 2nd for a day"},
        {0x00E7, "On credit, 1st reduced"},
        {0x0226, "Monthly bill (train)"},
        {0x0227, "Monthly bill (bus/metro)"},
        {0x059A, "Dalkorting"},
        {0x0626, "DALU Dalkorting"},
        {0x0675, "Night bus on credit"},
        {0x0692, "Off-peak East"},
        {0x069C, "Off-peak East"},
        {0x09C6, "Student weekend free"},
        {0x09C7, "Student week discount"},
        {0x09C9, "Student week free"},
        {0x09CA, "Student weekend discount"},
        {0x0BBD, "OV-fiets"},
    };
    for(size_t i = 0; i < COUNT_OF(products) && !is_gautrain; i++) {
        if(products[i].id == product) return products[i].name;
    }
    return NULL;
}

static void ovc_show_product(View* view, CardFile file) {
    enum {
        Company = 1,
        Product = 2,
        Validity = 13, // it has fields of its own
        FieldCount = 20,
    };
    enum {
        StartDate,
        StartTime,
        EndDate,
        EndTime,
        ValidityFieldCount = 9,
    };
    static const uint8_t lengths[FieldCount] = {8, 16, 16, 32, 8, 10, 8, 8, 8, 8, 8, 8, 8};
    static const uint8_t validity_lengths[ValidityFieldCount] = {14, 11, 14, 11};

    uint32_t fields[FieldCount];
    size_t position = 0;
    uint32_t bits = ovc_read_fields(file, &position, 0, lengths, FieldCount, fields);
    if((bits & (1 << Product)) == 0) return;

    uint8_t p = metroflip_card_view_add_page(view, "Product");
    const char* name = ovc_get_product_name(fields[Product]);
    if(name) {
        card_add(view, p, "", "%s", name);
    } else {
        card_add(view, p, "Number", "%lu", fields[Product]);
    }
    ovc_add_company(view, p, fields[Company]);
    if(bits & (1 << Validity)) {
        uint32_t validity[ValidityFieldCount];
        // The end of the fields before is the start of these
        ovc_read_fields(file, &position, 0, validity_lengths, ValidityFieldCount, validity);
        card_add_minutes(
            view,
            p,
            "Valid From",
            validity[StartDate] * MINUTES_PER_DAY + validity[StartTime],
            false);
        card_add_minutes(
            view, p, "Valid Until", validity[EndDate] * MINUTES_PER_DAY + validity[EndTime], false);
    }
}

// Much of the data is there twice, and a change goes to the older one of the two
static CardFile
    ovc_get_newer(CardFile first, CardFile second, size_t counter, uint8_t counter_length) {
    uint32_t age = card_file_get_bits(second, counter, counter_length) -
                   card_file_get_bits(first, counter, counter_length);
    return age >> (counter_length - 1) & 1 ? first : second;
}

/* The counter of the purses is right even if the index of the card, which tells the same, is
 * damaged */
static void ovc_add_balance(View* view, uint8_t page, const MfClassicData* data) {
    CardFile first = ovc_get_blocks(data, 39, 9, 16);
    CardFile second = ovc_get_blocks(data, 39, 10, 16);
    if(!first.size || !second.size) {
        card_add(view, page, "Balance", "Keys needed");
        return;
    }
    CardFile purse = is_gautrain ? ovc_get_newer(first, second, 30, 16) :
                                   ovc_get_newer(first, second, 56, 12);

    // The amount is the difference to the lowest one, which is -32768
    int32_t amount = card_file_get_bits(purse, is_gautrain ? 75 : 77, 16);
    ovc_add_money(view, page, "Balance", amount - 0x8000);
    if(!is_gautrain && card_file_get_bits(purse, 1, 2) == 3) {
        card_add(view, page, "Blocked", "Yes");
    }
}

static void ovc_show_settings(View* view, const MfClassicData* data) {
    CardFile first = ovc_get_blocks(data, 39, 11, 32);
    CardFile second = ovc_get_blocks(data, 39, 13, 32);
    if(!first.size || !second.size) return;
    CardFile index = ovc_get_newer(first, second, 10, 16);
    uint8_t sector = card_file_get_bits(index, 26, 1) ? 23 : 22;
    CardFile file = ovc_get_blocks(data, sector, 0, 3 * 16);
    size_t position = 48 + 5 + 14 + 43;
    uint8_t bits = card_file_get_bits(file, position, 2);
    if((bits & 2) == 0) return;
    position += bits & 1 ? 2 + 8 : 2;

    // The first 32 bits are the birthday of the holder, which is never displayed
    if(card_file_get_bits(file, position + 64, 3) == 5) {
        uint8_t p = metroflip_card_view_add_page(view, "Auto Top-Up");
        card_add_money(view, p, "Below", " EUR", card_file_get_bits(file, position + 67, 16));
        card_add_money(view, p, "Amount", " EUR", card_file_get_bits(file, position + 83, 16));
    }
}

static bool ovc_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    if(!ovc_is_read(data, 0)) return false;
    is_gautrain = data->block[1].data[0] == 0xB1;
    if(is_gautrain) metroflip_card_view_set_title(view, "Gautrain");

    uint8_t p = metroflip_card_view_add_page(view, "Overview");
    ovc_add_balance(view, p, data);
    CardFile holder = ovc_get_blocks(data, 0, 2, 16);
    if(is_gautrain) {
        uint32_t number = card_file_get_bits(ovc_get_blocks(data, 0, 0, 16), 0, 32);
        card_add(view, p, "Card", "%010lu", number);
    } else if(holder.size) {
        bool is_personal = card_file_get_bits(holder, 20, 4) == 2;
        card_add(view, p, "Type", is_personal ? "Personal" : "Anonymous");
    }
    uint32_t expiry = card_file_get_bits(ovc_get_blocks(data, 0, 1, 16), 88, 20);
    card_add_minutes(view, p, "Valid Until", expiry * MINUTES_PER_DAY, false);

    size_t missing = 0;
    for(uint8_t sector = 32; sector < 40; sector++) {
        if(!ovc_is_read(data, sector)) missing++;
    }
    if(missing) card_add(view, p, "", "Keys of %u sectors missing", missing);

    ovc_show_records(view, data);
    for(size_t i = 0; i < OVC_PRODUCTS; i++) {
        ovc_show_product(view, ovc_get_blocks(data, 32 + i / 5, i % 5 * 3, OVC_PRODUCT_SIZE));
    }
    if(!is_gautrain) ovc_show_settings(view, data);
    return true;
}

const CardPlugin card_plugin = {
    .title = "OV-chipkaart",
    .protocol = NfcProtocolMfClassic,
    .show = ovc_show,
};
