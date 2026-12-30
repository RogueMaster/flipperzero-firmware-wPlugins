#include "lbj_names.h"

#include <furi.h>

#define TAG "LbjNames"

#define NAMES_PATH        APP_ASSETS_PATH("names_en.bin")
#define NAMES_MAGIC       "LBJE"
#define NAMES_VERSION     1
#define NAMES_TRAIL_FIRST 0xA1

#define NAME_BYTES     10
#define ENGLISH_BYTES  24
#define SYLLABLE_BYTES 6

typedef struct {
    char magic[4];
    uint8_t version;
    uint8_t name_bytes;
    uint8_t english_bytes;
    uint8_t syllable_bytes;
    uint8_t first_lead;
    uint8_t rows;
    uint8_t columns;
    uint8_t reserved;
    uint16_t count;
    uint16_t reserved2;
} FURI_PACKED LbjNamesHeader;

typedef struct {
    uint8_t name[NAME_BYTES];
    char english[ENGLISH_BYTES];
} FURI_PACKED LbjNamesEntry;

struct LbjNames {
    File* file;
    bool loaded;
    LbjNamesHeader header;
};

/* What names end with, the longer ones first */
static const struct {
    const char* chinese;
    const char* english;
} name_endings[] = {
    {"\xBB\xB7\xCF\xDF", " Loop Line"}, /* huanxian */
    {"\xD6\xA7\xCF\xDF", " Branch"}, /* zhixian */
    {"\xCA\xE0\xC5\xA6", " Hub"}, /* shuniu */
    {"\xBF\xCD\xD7\xA8", " HSR"}, /* kezhuan, passenger dedicated */
    {"\xB8\xDF\xCC\xFA", " HSR"}, /* gaotie */
    {"\xB8\xDF\xCB\xD9", " HSR"}, /* gaosu */
    {"\xB3\xC7\xBC\xCA", " Intercity"}, /* chengji */
    {"\xBB\xFA\xB3\xA1", " Airport"}, /* jichang */
    {"\xCF\xDF", " Line"}, /* xian */
    {"\xB6\xAB", " East"},
    {"\xC4\xCF", " South"},
    {"\xCE\xF7", " West"},
    {"\xB1\xB1", " North"},
};

LbjNames* lbj_names_alloc(Storage* storage) {
    LbjNames* names = malloc(sizeof(LbjNames));
    names->file = storage_file_alloc(storage);
    names->loaded = false;

    if(storage_file_open(names->file, NAMES_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const LbjNamesHeader* header = &names->header;
        size_t got = storage_file_read(names->file, &names->header, sizeof(LbjNamesHeader));
        names->loaded = got == sizeof(LbjNamesHeader) &&
                        memcmp(header->magic, NAMES_MAGIC, sizeof(header->magic)) == 0 &&
                        header->version == NAMES_VERSION && header->name_bytes == NAME_BYTES &&
                        header->english_bytes == ENGLISH_BYTES &&
                        header->syllable_bytes == SYLLABLE_BYTES;
    }
    if(!names->loaded) {
        FURI_LOG_W(TAG, "No names at %s: they stay Chinese", NAMES_PATH);
        storage_file_close(names->file);
    }

    return names;
}

void lbj_names_free(LbjNames* names) {
    furi_check(names);
    if(names->loaded) storage_file_close(names->file);
    storage_file_free(names->file);
    free(names);
}

static bool lbj_names_read(LbjNames* names, uint32_t offset, void* data, size_t size) {
    return storage_file_seek(names->file, offset, true) &&
           storage_file_read(names->file, data, size) == size;
}

static bool lbj_names_find(LbjNames* names, const uint8_t* text, uint8_t length, char* english) {
    if(length > NAME_BYTES) return false;
    uint8_t key[NAME_BYTES] = {0};
    memcpy(key, text, length);

    uint32_t low = 0;
    uint32_t high = names->header.count;
    while(low < high) {
        uint32_t mid = (low + high) / 2;
        LbjNamesEntry entry;
        if(!lbj_names_read(
               names, sizeof(LbjNamesHeader) + mid * sizeof(entry), &entry, sizeof(entry))) {
            return false;
        }
        int order = memcmp(entry.name, key, sizeof(key));
        if(order == 0) {
            entry.english[ENGLISH_BYTES - 1] = '\0';
            snprintf(english, LBJ_ENGLISH_SIZE, "%s", entry.english);
            return true;
        }
        if(order < 0) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return false;
}

/* "?" for a character that has none */
static void lbj_names_syllable(LbjNames* names, uint8_t lead, uint8_t trail, char* syllable) {
    const LbjNamesHeader* header = &names->header;
    if(lead >= header->first_lead && lead < header->first_lead + header->rows &&
       trail >= NAMES_TRAIL_FIRST && trail < NAMES_TRAIL_FIRST + header->columns) {
        uint32_t index =
            (uint32_t)(lead - header->first_lead) * header->columns + (trail - NAMES_TRAIL_FIRST);
        uint32_t offset = sizeof(LbjNamesHeader) +
                          (uint32_t)header->count * sizeof(LbjNamesEntry) + index * SYLLABLE_BYTES;
        if(lbj_names_read(names, offset, syllable, SYLLABLE_BYTES) && syllable[0]) {
            syllable[SYLLABLE_BYTES] = '\0';
            return;
        }
    }
    syllable[0] = '?';
    syllable[1] = '\0';
}

static void lbj_names_spell(LbjNames* names, const uint8_t* text, uint8_t length, char* english) {
    size_t end = 0;
    bool in_word = false; /* the character before this one was spelled */
    english[0] = '\0';
    for(uint8_t i = 0; i < length;) {
        char syllable[SYLLABLE_BYTES + 1];
        bool spelled = false;
        if(text[i] < 0x80) {
            syllable[0] = (text[i] < ' ') ? ' ' : (char)text[i];
            syllable[1] = '\0';
            i += 1;
        } else {
            lbj_names_syllable(names, text[i], (i + 1 < length) ? text[i + 1] : 0, syllable);
            spelled = syllable[0] != '?';
            i += 2;
        }
        /* Xi'an, not Xian */
        bool apart = spelled && in_word && strchr("aeo", syllable[0]);
        if(spelled && !in_word) syllable[0] = (char)(syllable[0] - 'a' + 'A');
        end += snprintf(english + end, LBJ_ENGLISH_SIZE - end, "%s%s", apart ? "'" : "", syllable);
        if(end >= LBJ_ENGLISH_SIZE) return;
        in_word = spelled;
    }
}

bool lbj_names_get(
    LbjNames* names,
    const uint8_t* text,
    uint8_t length,
    char english[LBJ_ENGLISH_SIZE]) {
    furi_check(names);
    english[0] = '\0';
    while(length > 0 && (text[length - 1] == ' ' || text[length - 1] == 0x00))
        length--;
    /* Some locomotives pad the route name on the left */
    while(length > 0 && *text == ' ') {
        text++;
        length--;
    }
    if(!names->loaded || length == 0) return false;
    if(lbj_names_find(names, text, length, english)) return true;

    /* The ending in English, but only behind at least one whole character more.
     * A direction needs two: Jinan and Shangnan are not the south of anything */
    const char* ending = "";
    for(size_t i = 0; i < COUNT_OF(name_endings); i++) {
        uint8_t bytes = (uint8_t)strlen(name_endings[i].chinese);
        bool direction = i >= COUNT_OF(name_endings) - 4;
        if(length >= bytes + (direction ? 4 : 2) &&
           memcmp(text + length - bytes, name_endings[i].chinese, bytes) == 0) {
            ending = name_endings[i].english;
            length -= bytes;
            break;
        }
    }
    lbj_names_spell(names, text, length, english);
    size_t end = strlen(english);
    snprintf(english + end, LBJ_ENGLISH_SIZE - end, "%s", ending);
    return true;
}
