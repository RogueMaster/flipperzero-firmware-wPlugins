#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    char* id;
    char* display_name;
    unsigned char sort_group;
} PhraseCategory;

/* Canonical English phrase metadata, stored once regardless of language count. */
typedef struct {
    char* id;
    /* Foreign key into PhrasebookData.categories. */
    size_t category_index;
    char* english;
} PhraseDefinition;

typedef struct {
    /* Foreign key into PhrasebookData.definitions; it also determines display order. */
    size_t definition_index;
    char* translation;
    char* phonetic;
} Phrase;

typedef struct {
    char* code;
    char* display_name;
    /* Populated only while this is the language currently loaded from storage. */
    Phrase* phrases;
    size_t phrase_count;
    size_t phrase_capacity;
} Language;

/*
 * Owns all strings and dynamic arrays loaded from the TSV tables.
 * Language.phrases owns translation/pronunciation strings for at most the
 * currently selected language; English text and category membership remain in
 * definitions.
 */
typedef struct {
    /* Categories are sorted for display; definitions retain phrase-table order. */
    PhraseCategory* categories;
    size_t category_count;
    size_t category_capacity;

    PhraseDefinition* definitions;
    size_t definition_count;
    size_t definition_capacity;

    Language* languages;
    size_t language_count;
    size_t language_capacity;

    /* SIZE_MAX when no language translations are resident. */
    size_t loaded_language_index;
} PhrasebookData;

bool phrasebook_data_load(PhrasebookData* data);
bool phrasebook_data_load_language(PhrasebookData* data, size_t language_index);
void phrasebook_data_free(PhrasebookData* data);

const char* phrasebook_category_name(const PhrasebookData* data, size_t category_index);

size_t phrasebook_count_phrases_in_category(
    const PhrasebookData* data,
    const Language* language,
    size_t category_index);

const Phrase* phrasebook_get_phrase_in_category(
    const PhrasebookData* data,
    const Language* language,
    size_t category_index,
    size_t category_position);

const PhraseDefinition*
    phrasebook_get_definition(const PhrasebookData* data, const Phrase* phrase);
