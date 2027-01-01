#include "phrasebook_data.h"

#include <furi.h>
#include <storage/storage.h>
#include <toolbox/stream/buffered_file_stream.h>
#include <toolbox/stream/stream.h>

#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define PHRASEBOOK_LANGUAGES_PATH    APP_ASSETS_PATH("languages.tsv")
#define PHRASEBOOK_CATEGORIES_PATH   APP_ASSETS_PATH("categories.tsv")
#define PHRASEBOOK_PHRASES_PATH      APP_ASSETS_PATH("phrases.tsv")
#define PHRASEBOOK_TRANSLATIONS_PATH APP_ASSETS_PATH("translations.tsv")
#define PHRASEBOOK_MAX_FIELD_COUNT   4

/*
 * Startup loads languages.tsv, categories.tsv and phrases.tsv. translations.tsv is
 * scanned later when the user chooses a language, keeping only one language's
 * translation and pronunciation strings resident at a time.
 */
typedef bool (*PhrasebookRowCallback)(PhrasebookData* data, char** fields);

static char* phrasebook_copy_string(const char* source) {
    const size_t length = strlen(source);
    char* copy = malloc(length + 1);

    if(copy != NULL) {
        memcpy(copy, source, length + 1);
    }

    return copy;
}

static bool phrasebook_split_tsv_row(char* row, char** fields, size_t field_count) {
    furi_assert(field_count <= PHRASEBOOK_MAX_FIELD_COUNT);

    char* cursor = row;

    for(size_t index = 0; index < field_count - 1; index++) {
        fields[index] = cursor;

        char* separator = strchr(cursor, '\t');
        if(separator == NULL) {
            return false;
        }

        *separator = '\0';
        cursor = separator + 1;
    }

    if(strchr(cursor, '\t') != NULL) {
        return false;
    }

    fields[field_count - 1] = cursor;
    return true;
}

static bool phrasebook_reserve_languages(PhrasebookData* data) {
    if(data->language_count < data->language_capacity) {
        return true;
    }

    const size_t new_capacity = data->language_capacity == 0 ? 4 : data->language_capacity * 2;
    Language* languages = realloc(data->languages, new_capacity * sizeof(Language));

    if(languages == NULL) {
        return false;
    }

    data->languages = languages;
    data->language_capacity = new_capacity;
    return true;
}

static bool phrasebook_reserve_categories(PhrasebookData* data) {
    if(data->category_count < data->category_capacity) {
        return true;
    }

    const size_t new_capacity = data->category_capacity == 0 ? 4 : data->category_capacity * 2;
    PhraseCategory* categories = realloc(data->categories, new_capacity * sizeof(PhraseCategory));

    if(categories == NULL) {
        return false;
    }

    data->categories = categories;
    data->category_capacity = new_capacity;
    return true;
}

static bool phrasebook_reserve_definitions(PhrasebookData* data) {
    if(data->definition_count < data->definition_capacity) {
        return true;
    }

    const size_t new_capacity = data->definition_capacity == 0 ? 16 :
                                                                 data->definition_capacity * 2;
    PhraseDefinition* definitions =
        realloc(data->definitions, new_capacity * sizeof(PhraseDefinition));

    if(definitions == NULL) {
        return false;
    }

    data->definitions = definitions;
    data->definition_capacity = new_capacity;
    return true;
}

static bool phrasebook_reserve_phrases(Language* language) {
    if(language->phrase_count < language->phrase_capacity) {
        return true;
    }

    const size_t new_capacity = language->phrase_capacity == 0 ? 16 :
                                                                 language->phrase_capacity * 2;
    Phrase* phrases = realloc(language->phrases, new_capacity * sizeof(Phrase));

    if(phrases == NULL) {
        return false;
    }

    language->phrases = phrases;
    language->phrase_capacity = new_capacity;
    return true;
}

static Language* phrasebook_find_language(PhrasebookData* data, const char* code) {
    for(size_t index = 0; index < data->language_count; index++) {
        if(strcmp(data->languages[index].code, code) == 0) {
            return &data->languages[index];
        }
    }

    return NULL;
}

static bool
    phrasebook_find_category(const PhrasebookData* data, const char* id, size_t* category_index) {
    for(size_t index = 0; index < data->category_count; index++) {
        if(strcmp(data->categories[index].id, id) == 0) {
            *category_index = index;
            return true;
        }
    }

    return false;
}

static bool phrasebook_find_definition(
    const PhrasebookData* data,
    const char* id,
    size_t* definition_index) {
    for(size_t index = 0; index < data->definition_count; index++) {
        if(strcmp(data->definitions[index].id, id) == 0) {
            *definition_index = index;
            return true;
        }
    }

    return false;
}

static bool phrasebook_add_language_row(PhrasebookData* data, char** fields) {
    if((fields[0][0] == '\0') || (fields[1][0] == '\0') ||
       (phrasebook_find_language(data, fields[0]) != NULL) ||
       !phrasebook_reserve_languages(data)) {
        return false;
    }

    Language language = {
        .code = phrasebook_copy_string(fields[0]),
        .display_name = phrasebook_copy_string(fields[1]),
    };

    if((language.code == NULL) || (language.display_name == NULL)) {
        free(language.code);
        free(language.display_name);
        return false;
    }

    data->languages[data->language_count++] = language;
    return true;
}

static bool phrasebook_add_category_row(PhrasebookData* data, char** fields) {
    static const char* const groups[] = {"first", "second", "normal", "last"};
    size_t group = 0;
    while(group < COUNT_OF(groups) && strcmp(fields[2], groups[group]) != 0) {
        group++;
    }

    size_t existing;
    if(!fields[0][0] || !fields[1][0] || group == COUNT_OF(groups) ||
       phrasebook_find_category(data, fields[0], &existing) ||
       !phrasebook_reserve_categories(data)) {
        return false;
    }

    PhraseCategory category = {
        .id = phrasebook_copy_string(fields[0]),
        .display_name = phrasebook_copy_string(fields[1]),
        .sort_group = group,
    };

    if((category.id == NULL) || (category.display_name == NULL)) {
        free(category.id);
        free(category.display_name);
        return false;
    }

    data->categories[data->category_count++] = category;
    return true;
}

static bool phrasebook_add_definition_row(PhrasebookData* data, char** fields) {
    if((fields[0][0] == '\0') || (fields[1][0] == '\0') || (fields[2][0] == '\0')) {
        return false;
    }

    size_t unused_definition_index;
    if(phrasebook_find_definition(data, fields[0], &unused_definition_index)) {
        return false;
    }

    size_t category_index;
    if(!phrasebook_find_category(data, fields[1], &category_index) ||
       !phrasebook_reserve_definitions(data)) {
        return false;
    }

    PhraseDefinition definition = {
        .id = phrasebook_copy_string(fields[0]),
        .category_index = category_index,
        .english = phrasebook_copy_string(fields[2]),
    };

    if((definition.id == NULL) || (definition.english == NULL)) {
        free(definition.id);
        free(definition.english);
        return false;
    }

    data->definitions[data->definition_count++] = definition;
    return true;
}

static bool phrasebook_add_translation_row(PhrasebookData* data, char** fields) {
    if((fields[0][0] == '\0') || (data->loaded_language_index >= data->language_count)) {
        return false;
    }

    Language* language = &data->languages[data->loaded_language_index];

    /* Only the selected language retains strings after this row is parsed. */
    if(strcmp(fields[0], language->code) != 0) {
        return true;
    }

    if((fields[1][0] == '\0') || (fields[2][0] == '\0')) {
        return false;
    }

    size_t definition_index;

    if(!phrasebook_find_definition(data, fields[1], &definition_index)) {
        return false;
    }

    /*
     * The (language, definition) pair is the translations table's logical key.
     * Only present rows become Phrase objects, so an omitted row hides that
     * phrase for this language without needing a placeholder value.
     */
    for(size_t index = 0; index < language->phrase_count; index++) {
        if(language->phrases[index].definition_index == definition_index) {
            return false;
        }
    }

    Phrase phrase = {
        .definition_index = definition_index,
        .translation = phrasebook_copy_string(fields[2]),
        .phonetic = phrasebook_copy_string(fields[3]),
    };

    if((phrase.translation == NULL) || (phrase.phonetic == NULL)) {
        free(phrase.translation);
        free(phrase.phonetic);
        return false;
    }

    if(!phrasebook_reserve_phrases(language)) {
        free(phrase.translation);
        free(phrase.phonetic);
        return false;
    }

    language->phrases[language->phrase_count++] = phrase;
    return true;
}

static bool phrasebook_load_table(
    PhrasebookData* data,
    Storage* storage,
    const char* path,
    size_t field_count,
    const char* expected_header,
    PhrasebookRowCallback row_callback) {
    Stream* stream = buffered_file_stream_alloc(storage);
    const bool opened = buffered_file_stream_open(stream, path, FSAM_READ, FSOM_OPEN_EXISTING);
    bool success = opened;
    bool found_row = false;
    bool found_header = false;
    FuriString* line = furi_string_alloc();

    /* Headers are deliberately strict; blank lines, comments, and a UTF-8 BOM are tolerated. */
    while(success && !stream_eof(stream)) {
        furi_string_reset(line);
        /* A storage read can fail before EOF. Stop instead of retrying the same byte. */
        if(!stream_read_line(stream, line)) {
            success = stream_eof(stream);
            break;
        }
        furi_string_trim(line, "\r\n");

        const char* row_text = furi_string_get_cstr(line);

        if(!found_header && (furi_string_size(line) >= 3) && ((uint8_t)row_text[0] == 0xEF) &&
           ((uint8_t)row_text[1] == 0xBB) && ((uint8_t)row_text[2] == 0xBF)) {
            row_text += 3;
        }

        if((row_text[0] == '\0') || (row_text[0] == '#')) {
            continue;
        }

        if(!found_header) {
            found_header = strcmp(row_text, expected_header) == 0;
            success = found_header;
            continue;
        }

        char* row = phrasebook_copy_string(row_text);
        if(row == NULL) {
            success = false;
            break;
        }

        char* fields[PHRASEBOOK_MAX_FIELD_COUNT];
        const bool valid_row = phrasebook_split_tsv_row(row, fields, field_count);
        success = valid_row && row_callback(data, fields);
        found_row = found_row || success;

        free(row);
    }

    furi_string_free(line);
    buffered_file_stream_close(stream);
    stream_free(stream);

    return success && found_header && found_row;
}

static void phrasebook_sort_languages(PhrasebookData* data) {
    for(size_t index = 1; index < data->language_count; index++) {
        Language language = data->languages[index];
        size_t destination = index;

        while((destination > 0) &&
              (strcmp(data->languages[destination - 1].display_name, language.display_name) > 0)) {
            data->languages[destination] = data->languages[destination - 1];
            destination--;
        }

        data->languages[destination] = language;
    }
}

static int phrasebook_compare_categories(const PhraseCategory* left, const PhraseCategory* right) {
    const uint8_t left_group = left->sort_group;
    const uint8_t right_group = right->sort_group;

    if(left_group != right_group) {
        return left_group < right_group ? -1 : 1;
    }

    return strcmp(left->display_name, right->display_name);
}

static void phrasebook_sort_categories(PhrasebookData* data) {
    for(size_t index = 1; index < data->category_count; index++) {
        PhraseCategory category = data->categories[index];
        size_t destination = index;

        while((destination > 0) &&
              (phrasebook_compare_categories(&data->categories[destination - 1], &category) > 0)) {
            data->categories[destination] = data->categories[destination - 1];
            destination--;
        }

        data->categories[destination] = category;
    }
}

static void phrasebook_sort_phrases(Language* language) {
    for(size_t index = 1; index < language->phrase_count; index++) {
        Phrase phrase = language->phrases[index];
        size_t destination = index;

        while((destination > 0) &&
              (language->phrases[destination - 1].definition_index > phrase.definition_index)) {
            language->phrases[destination] = language->phrases[destination - 1];
            destination--;
        }

        language->phrases[destination] = phrase;
    }
}

static void phrasebook_clear_language(Language* language) {
    for(size_t phrase_index = 0; phrase_index < language->phrase_count; phrase_index++) {
        free(language->phrases[phrase_index].translation);
        free(language->phrases[phrase_index].phonetic);
    }

    free(language->phrases);
    language->phrases = NULL;
    language->phrase_count = 0;
    language->phrase_capacity = 0;
}

bool phrasebook_data_load(PhrasebookData* data) {
    furi_check(data);
    memset(data, 0, sizeof(PhrasebookData));
    data->loaded_language_index = SIZE_MAX;

    Storage* storage = furi_record_open(RECORD_STORAGE);

    bool success = phrasebook_load_table(
        data,
        storage,
        PHRASEBOOK_LANGUAGES_PATH,
        2,
        "language_code\tlanguage_name",
        phrasebook_add_language_row);

    success = success && phrasebook_load_table(
                             data,
                             storage,
                             PHRASEBOOK_CATEGORIES_PATH,
                             3,
                             "category_id\tcategory_name\tsort_group",
                             phrasebook_add_category_row);
    /* Resolve phrase references against the final menu indices. */
    phrasebook_sort_categories(data);

    success = success && phrasebook_load_table(
                             data,
                             storage,
                             PHRASEBOOK_PHRASES_PATH,
                             3,
                             "phrase_id\tcategory_id\tenglish",
                             phrasebook_add_definition_row);

    furi_record_close(RECORD_STORAGE);

    if(!success) {
        phrasebook_data_free(data);
        return false;
    }

    /* Menu presentation order is independent of the metadata-table order. */
    phrasebook_sort_languages(data);

    return true;
}

bool phrasebook_data_load_language(PhrasebookData* data, size_t language_index) {
    furi_check(data);

    if(language_index >= data->language_count) {
        return false;
    }

    if(data->loaded_language_index == language_index) {
        return true;
    }

    if(data->loaded_language_index < data->language_count) {
        phrasebook_clear_language(&data->languages[data->loaded_language_index]);
    }

    data->loaded_language_index = language_index;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    const bool success = phrasebook_load_table(
        data,
        storage,
        PHRASEBOOK_TRANSLATIONS_PATH,
        4,
        "language_code\tphrase_id\ttranslation\tpronunciation",
        phrasebook_add_translation_row);
    furi_record_close(RECORD_STORAGE);

    Language* language = &data->languages[language_index];
    if(!success) {
        phrasebook_clear_language(language);
        data->loaded_language_index = SIZE_MAX;
        return false;
    }

    /* Translation-file order is irrelevant; phrase-table order is authoritative. */
    phrasebook_sort_phrases(language);
    return true;
}

void phrasebook_data_free(PhrasebookData* data) {
    if(data == NULL) {
        return;
    }

    for(size_t language_index = 0; language_index < data->language_count; language_index++) {
        Language* language = &data->languages[language_index];

        phrasebook_clear_language(language);

        free(language->code);
        free(language->display_name);
    }

    for(size_t index = 0; index < data->definition_count; index++) {
        free(data->definitions[index].id);
        free(data->definitions[index].english);
    }

    for(size_t index = 0; index < data->category_count; index++) {
        free(data->categories[index].id);
        free(data->categories[index].display_name);
    }

    free(data->languages);
    free(data->definitions);
    free(data->categories);
    memset(data, 0, sizeof(PhrasebookData));
}

const char* phrasebook_category_name(const PhrasebookData* data, size_t category_index) {
    if((data == NULL) || (category_index >= data->category_count)) {
        return "Unknown";
    }

    return data->categories[category_index].display_name;
}

const PhraseDefinition*
    phrasebook_get_definition(const PhrasebookData* data, const Phrase* phrase) {
    if((data == NULL) || (phrase == NULL) ||
       (phrase->definition_index >= data->definition_count)) {
        return NULL;
    }

    return &data->definitions[phrase->definition_index];
}

size_t phrasebook_count_phrases_in_category(
    const PhrasebookData* data,
    const Language* language,
    size_t category_index) {
    if((data == NULL) || (language == NULL) || (category_index >= data->category_count)) {
        return 0;
    }

    size_t count = 0;

    for(size_t index = 0; index < language->phrase_count; index++) {
        const PhraseDefinition* definition =
            phrasebook_get_definition(data, &language->phrases[index]);

        if((definition != NULL) && (definition->category_index == category_index)) {
            count++;
        }
    }

    return count;
}

const Phrase* phrasebook_get_phrase_in_category(
    const PhrasebookData* data,
    const Language* language,
    size_t category_index,
    size_t category_position) {
    if((data == NULL) || (language == NULL) || (category_index >= data->category_count)) {
        return NULL;
    }

    size_t found = 0;

    for(size_t index = 0; index < language->phrase_count; index++) {
        const Phrase* phrase = &language->phrases[index];
        const PhraseDefinition* definition = phrasebook_get_definition(data, phrase);

        if((definition == NULL) || (definition->category_index != category_index)) {
            continue;
        }

        if(found == category_position) {
            return phrase;
        }

        found++;
    }

    return NULL;
}
