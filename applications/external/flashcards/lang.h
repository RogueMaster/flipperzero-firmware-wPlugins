/* Alle sichtbaren Texte in beiden Sprachen: X(Name, Englisch, Deutsch).
   Platzhalter (%u, %lu) muessen in beiden Sprachen gleich sein, das prueft tests/test_texte.py.
   StrBar = Fusszeile, StrRow = Menuezeile, StrMsg = Meldung mit hoechstens vier Zeilen. */
#pragma once

#define STRINGS(X)                                                                                \
    X(StrLoading, "One moment ...", "Einen Moment ...")                                           \
    X(StrTitleEmpty, "No decks yet", "Noch keine Stapel")                                         \
    X(StrRowGet, "+ Get decks from Anki", "+ Stapel aus Anki holen")                              \
    X(StrRowImport, "+ Import a file", "+ Datei importieren")                                     \
    X(StrRowSettings, "Settings", "Einstellungen")                                                \
    X(StrNew, "New", "Neu")                                                                       \
    X(StrLearn, "Learn", "Lernen")                                                                \
    X(StrDue, "Due", "Fällig")                                                                    \
    X(StrBarStudy, "OK: Study", "OK: Lernen")                                                     \
    X(StrBarDoneToday, "Done for today", "Für heute fertig")                                      \
    X(StrBarMore, "→ More", "→ Mehr")                                                             \
    X(StrRowStats, "Statistics", "Statistik")                                                     \
    X(StrRowReset, "Reset progress", "Fortschritt zurücksetzen")                                  \
    X(StrRowDelete, "Delete deck", "Stapel löschen")                                              \
    X(StrBarCards, "%lu cards", "%lu Karten")                                                     \
    X(StrStatNew, "New", "Neu")                                                                   \
    X(StrStatLearning, "Learning", "Im Lernen")                                                   \
    X(StrStatMature, "Mature (21+ days)", "Gefestigt (ab 21 Tagen)")                              \
    X(StrStatTomorrow, "Due tomorrow", "Fällig morgen")                                           \
    X(StrStatWeek, "Due within 7 days", "Fällig in 7 Tagen")                                      \
    X(StrRowPerDay, "New cards per day", "Neue Karten am Tag")                                    \
    X(StrRowDirection, "Direction", "Abfrage")                                                    \
    X(StrRowFont, "Font", "Schrift")                                                              \
    X(StrRowLight, "Backlight", "Licht")                                                          \
    X(StrRowLanguage, "Language", "Sprache")                                                      \
    X(StrFrontBack, "front → back", "vorn → hinten")                                              \
    X(StrBackFront, "back → front", "hinten → vorn")                                              \
    X(StrFontNormal, "normal", "normal")                                                          \
    X(StrFontBold, "bold", "fett")                                                                \
    X(StrLightOn, "stays on", "bleibt an")                                                        \
    X(StrLightAuto, "automatic", "automatisch")                                                   \
    X(StrLanguageName, "English", "Deutsch")                                                      \
    X(StrWaitMinutes, "%u min", "%u min")                                                         \
    X(StrWaitDays, "%u d", "%u T")                                                                \
    X(StrWaitMonths, "%u mo", "%u Mon")                                                           \
    X(StrWaitYears, "%u.%u y", "%u,%u J")                                                         \
    X(StrAgain, "Again", "Falsch")                                                                \
    X(StrHard, "Hard", "Schwer")                                                                  \
    X(StrGood, "Good", "Gut")                                                                     \
    X(StrEasy, "Easy", "Leicht")                                                                  \
    X(StrBarLeft, "%lu left", "noch %lu")                                                         \
    X(StrBarAnswer, "OK: Answer", "OK: Antwort")                                                  \
    X(StrEmptySide, "(empty)", "(leer)")                                                          \
    X(StrWellDone, "Well done!", "Geschafft!")                                                    \
    X(StrResult, "%u answers, %u %% correct", "%u Antworten, %u %% gewusst")                      \
    X(StrNothingDue, "Nothing more due today.", "Heute ist nichts mehr fällig.")                  \
    X(StrBarUndo, "← Undo", "← Rückgängig")                                                       \
    X(StrBarFinish, "OK: Done", "OK: Fertig")                                                     \
    X(StrBarCancel, "← Cancel", "← Abbrechen")                                                    \
    X(StrBarYes, "OK: Yes", "OK: Ja")                                                             \
    X(StrBarOk, "OK", "OK")                                                                       \
    X(StrGetSteps,                                                                                \
      "Scan this,\nconvert your\nAnki deck,\ncopy the .txt\nto SD card:\napps_data/\nflashcards", \
      "Scannen,\nAnki-Stapel\numwandeln,\n.txt kopieren\nauf SD-Karte:\napps_data/\nflashcards")  \
    X(StrFailed, "That did not work", "Das ging nicht")                                           \
    X(StrMsgOpen, "The file cannot be opened.", "Die Datei lässt sich nicht öffnen.")             \
    X(StrMsgEmpty,                                                                                \
      "There are no cards in this file. Expected: question, tab, answer.",                        \
      "In der Datei stehen keine Karten. Erwartet wird: Frage, Tabulator, Antwort.")              \
    X(StrMsgSave,                                                                                 \
      "Your progress cannot be saved. Is the SD card full?",                                      \
      "Der Lernstand lässt sich nicht speichern. Ist die SD-Karte voll?")                         \
    X(StrBigDeck, "Large deck", "Großer Stapel")                                                  \
    X(StrMsgTruncated,                                                                            \
      "This deck does not fit into memory. Only the first %lu cards are loaded.",                 \
      "Der Stapel ist zu groß für den Speicher. Geladen sind die ersten %lu Karten.")             \
    X(StrManyDecks, "Too many decks", "Zu viele Stapel")                                          \
    X(StrMsgManyDecks,                                                                            \
      "The list only holds %u decks. Delete some that you no longer need.",                       \
      "In die Liste passen nur %u Stapel. Lösche welche, die du nicht mehr brauchst.")            \
    X(StrNotSaved, "Not saved", "Nicht gespeichert")                                              \
    X(StrMsgNotSaved,                                                                             \
      "Your progress could not be written. Is the SD card still inserted?",                       \
      "Der Lernstand ließ sich nicht schreiben. Ist die SD-Karte noch eingelegt?")                \
    X(StrImported, "Imported", "Importiert")                                                      \
    X(StrMsgImported, "The deck is now in your list.", "Der Stapel ist jetzt in der Liste.")      \
    X(StrMsgCopy, "The file could not be copied.", "Die Datei ließ sich nicht kopieren.")         \
    X(StrConvertFirst, "Convert it first", "Erst umwandeln")                                      \
    X(StrMsgConvert,                                                                              \
      "Anki packages need the converter. See \"Get decks from Anki\" in the list.",               \
      "Anki-Pakete brauchen den Konverter. Siehe „Stapel aus Anki holen“ in der Liste.")          \
    X(StrMsgType,                                                                                 \
      "Only .txt, .tsv and .csv files can be read.",                                              \
      "Lesen lassen sich nur .txt, .tsv und .csv.")                                               \
    X(StrAlreadyThere, "Already there", "Schon da")                                               \
    X(StrMsgAlready,                                                                              \
      "This deck is already in your list.",                                                       \
      "Dieser Stapel ist bereits in der Liste.")                                                  \
    X(StrAskReplace, "Replace deck?", "Stapel ersetzen?")                                         \
    X(StrMsgReplace,                                                                              \
      "There already is a deck with this file name. Your progress is kept.",                      \
      "Einen Stapel mit diesem Dateinamen gibt es schon. Dein Lernstand bleibt erhalten.")        \
    X(StrAskReset, "Reset progress?", "Zurücksetzen?")                                            \
    X(StrMsgReset,                                                                                \
      "All cards will count as new. This cannot be undone.",                                      \
      "Alle Karten gelten danach als neu. Das lässt sich nicht rückgängig machen.")               \
    X(StrAskDelete, "Delete deck?", "Stapel löschen?")                                            \
    X(StrMsgDelete,                                                                               \
      "Cards and progress are removed from the SD card for good.",                                \
      "Karten und Lernstand verschwinden von der SD-Karte. Das ist endgültig.")                   \
    X(StrCheckClock, "Check the clock", "Uhrzeit prüfen")                                         \
    X(StrMsgClock,                                                                                \
      "The date is wrong, so due dates will be too. Connect the Flipper app to set it.",          \
      "Das Datum stimmt nicht, also auch kein Termin. Die Flipper-App stellt es beim Verbinden.")

#define STRING_ID(id, en, de) id,
typedef enum {
    STRINGS(STRING_ID) StrCount
} StrId;
#undef STRING_ID

/* Wird so gespeichert. 0 steht auch in Einstellungen aus der Zeit vor der Sprachwahl. */
typedef enum {
    LanguageUnset,
    LanguageEnglish,
    LanguageGerman,
    LanguageCount,
} Language;

void strings_set_language(Language language);
const char* tr(StrId id);

/* Kleiner Stapel, der beim ersten Start die Bedienung erklaert. */
const char* sample_deck_file(void);
const char* sample_deck_text(void);
