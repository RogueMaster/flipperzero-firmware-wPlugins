// The files. golden.paxton is a promise: every later version has to open it.
#include "../paxton_file.h"
#include "check.h"
#include "sample_fob.h"

#define GOLDEN "test/golden.paxton"
#define SAVED  PAXTON_FOLDER "/test.paxton"
#define KEY    EXT_PATH("lfrfid/Paxton_69278870_EM4100.rfid")

bool stub_card_full = false;
static Storage card;

static void read_text(const char* path, char* text, size_t size) {
    FILE* f = fopen(path, "rb");
    size_t length = f ? fread(text, 1, size - 1, f) : 0;
    text[length] = 0;
    if(f) fclose(f);
    char* to = text; // Git may have made the line ends CRLF
    for(char* from = text; *from; from++)
        if(*from != '\r') *to++ = *from;
    *to = 0;
}

static void test_format(void) {
    char golden[2000], saved[2000];
    PaxtonFob fob = {0};
    CHECK(paxton_file_load(&card, GOLDEN, &fob), "does not open");
    CHECK(!memcmp(&fob, &sample_fob, sizeof(fob)), "reads differently");
    CHECK(paxton_file_save(&card, SAVED, &sample_fob), "not saved");
    read_text(GOLDEN, golden, sizeof(golden));
    read_text(SAVED, saved, sizeof(saved));
    CHECK(!strcmp(golden, saved), "the format changed:\n%s", saved);

    PaxtonFob part = sample_fob;
    part.known = 0xFB;
    CHECK(paxton_file_save(&card, SAVED, &part) && paxton_file_load(&card, SAVED, &fob), "part");
    CHECK(
        fob.known == 0xFB && !fob.page[2] && fob.page[3] == part.page[3],
        "a page that was not read");

    static const char* const damage[][2] = {
        {"Version: 1", "Version: 2"},
        {"Paxton fob", "NFC device"},
        {"Chip: Hitag2", "Chip: HitagS"},
        {" 00 00 10\n", " 00\n"},
        {"Known: 01 01 01", "Known:"},
    };
    for(size_t i = 0; i < sizeof(damage) / sizeof(damage[0]); i++) {
        const char* at = strstr(golden, damage[i][0]);
        CHECK(at, "%s", damage[i][0]);
        FILE* f = fopen(SAVED, "wb");
        fprintf(
            f, "%.*s%s%s", (int)(at - golden), golden, damage[i][1], at + strlen(damage[i][0]));
        fclose(f);
        fob = sample_fob;
        CHECK(!paxton_file_load(&card, SAVED, &fob), "opens with %s", damage[i][1]);
        CHECK(!memcmp(&fob, &sample_fob, sizeof(fob)), "changed the fob in hand");
    }

    card.full = true;
    CHECK(!paxton_file_save(&card, SAVED, &sample_fob), "a full card went unnoticed");
    CHECK(!storage_common_exists(&card, SAVED), "left half a file behind");
    card.full = false;
}

static void test_export(void) {
    PaxtonInfo info;
    paxton_fob_info(&sample_fob, &info);
    remove(KEY);

    stub_card_full = true;
    CHECK(paxton_file_export(&card, &info) == PaxtonExportFailed, "a full card went unnoticed");
    CHECK(!storage_common_exists(&card, KEY), "left half a key behind");
    stub_card_full = false;

    CHECK(paxton_file_export(&card, &info) == PaxtonExportDone, "not exported");
    uint8_t id[6] = {0};
    FILE* f = fopen(KEY, "rb");
    CHECK(f && fread(id, 1, 6, f) == 5 && !memcmp(id, "\x00\x04\x21\x1C\x96", 5), "wrong ID");
    if(f) fclose(f);
    CHECK(paxton_file_export(&card, &info) == PaxtonExportExists, "exported before");

    f = fopen(KEY, "wb");
    fwrite("other", 1, 5, f);
    fclose(f);
    CHECK(paxton_file_export(&card, &info) == PaxtonExportNameTaken, "took another key's name");
    f = fopen(KEY, "rb");
    CHECK(fread(id, 1, 5, f) == 5 && !memcmp(id, "other", 5), "changed another key");
    fclose(f);
}

// A Switch2 user token holds two numbers: one to show and one for the key
static void test_export_switch2(void) {
    const PaxtonFob user = {
        {0, PAXTON_PASSWORD, 0, 0, 0x84030140, 0xB5B229D8, 0x3A201840, 0x0C201084},
        PAXTON_ALL_PAGES};
    PaxtonInfo info;
    paxton_fob_info(&user, &info);
    const char* key = EXT_PATH("lfrfid/Paxton_00102066_EM4100.rfid");
    remove(key);
    CHECK(paxton_file_export(&card, &info) == PaxtonExportDone, "not exported");
    uint8_t id[6] = {0};
    FILE* f = fopen(key, "rb");
    CHECK(f && fread(id, 1, 6, f) == 5 && !memcmp(id, "\x00\x05\x95\xBF\xA6", 5), "wrong ID");
    if(f) fclose(f);
}

int main(void) {
    test_format();
    test_export();
    test_export_switch2();
    printf("files: %d failures\n", failures);
    return failures != 0;
}
