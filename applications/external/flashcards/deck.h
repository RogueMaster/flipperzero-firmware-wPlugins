/* Stapel: Textdatei einlesen, Lernstand speichern, naechste Karte waehlen. */
#pragma once
#include "srs.h"
#include "text.h"
#include <storage/storage.h>

#define FLASHCARDS_DIR          EXT_PATH("apps_data/flashcards")
#define FLASHCARDS_PROGRESS_DIR FLASHCARDS_DIR "/lernstand"

#define DECK_CHUNK     128
#define DECK_MAX_CARDS 4096
#define DECK_FIELD_MAX 1600 /* Byte je Kartenseite */
#define DECK_FILE_MAX  96
#define DECK_TITLE_MAX 48
#define DECK_PATH_MAX  192

#define DECK_MATURE_DAYS 21

typedef struct {
    uint32_t offset; /* Position der Karte in der Datei */
    uint32_t key; /* Hash der Karten-ID, verbindet Karte und Lernstand */
    Srs srs;
} Card;

typedef struct {
    char separator;
    bool html;
    int8_t key_column; /* ab 1, 0 = keine */
    int8_t srs_column;
    uint32_t skip_columns; /* Bitmaske: Notiztyp, Stapel, Tags, ... */
    uint32_t glyph_offset;
    uint16_t glyph_count;
    uint32_t data_offset;
} DeckFormat;

typedef struct {
    uint16_t day;
    uint16_t new_done;
    uint16_t reviews_done;
    uint16_t ignore_import; /* 1 nach dem Zuruecksetzen: Anki-Stand nicht wieder einspielen */
} DayStats;

typedef struct {
    uint16_t fresh; /* neue Karten, die heute noch drankommen */
    uint16_t learning;
    uint16_t review;
} DeckCounts;

typedef struct {
    uint32_t fresh;
    uint32_t learning;
    uint32_t mature; /* Abstand ab DECK_MATURE_DAYS */
    uint32_t tomorrow;
    uint32_t week; /* in den naechsten 7 Tagen, ohne heute */
} DeckStats;

typedef struct {
    Storage* storage;
    File* file;
    char file_name[DECK_FILE_MAX];
    char title[DECK_TITLE_MAX];
    DeckFormat format;
    Card* chunks[DECK_MAX_CARDS / DECK_CHUNK];
    uint32_t count;
    bool truncated; /* nicht alle Karten passten in den Speicher */
    DayStats stats;
    GlyphCache glyphs;
} Deck;

typedef enum {
    DeckOk,
    DeckErrorOpen,
    DeckErrorEmpty,
    DeckErrorSave,
} DeckError;

bool deck_is_supported(const char* file_name);
/* Liest nur den Titel aus dem Kopf der Datei. */
void deck_read_title(Storage* storage, const char* file_name, char* title, size_t size);

Deck* deck_alloc(Storage* storage);
void deck_free(Deck* deck);
DeckError deck_open(Deck* deck, const char* file_name, SrsClock now);

Card* deck_card(Deck* deck, uint32_t index);
/* Schreibt "Frage \n TRENNLINIE Antwort" nach text, answer_at zeigt auf die Trennlinie. */
bool deck_read_card(
    Deck* deck,
    uint32_t index,
    bool swap_sides,
    char* text,
    size_t size,
    size_t* answer_at);

DeckCounts deck_counts(Deck* deck, SrsClock now, uint16_t new_per_day);
DeckStats deck_stats(Deck* deck, SrsClock now);
/* Liefert -1, wenn fuer heute nichts mehr uebrig ist. */
int32_t deck_pick(Deck* deck, SrsClock now, uint16_t new_per_day, uint32_t random);

bool deck_save_card(Deck* deck, uint32_t index);
bool deck_save_all(Deck* deck);
bool deck_reset_progress(Deck* deck);
bool deck_delete(Deck* deck);
