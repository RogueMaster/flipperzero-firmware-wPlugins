#include "lang.h"
#include <stdbool.h>

#define STRING_EN(id, en, de) en,
#define STRING_DE(id, en, de) de,
static const char* const english[StrCount] = {STRINGS(STRING_EN)};
static const char* const german[StrCount] = {STRINGS(STRING_DE)};

static bool use_german = false;

void strings_set_language(Language language) {
    use_german = language == LanguageGerman;
}

const char* tr(StrId id) {
    return use_german ? german[id] : english[id];
}

const char* sample_deck_file(void) {
    return use_german ? "Erste_Schritte.txt" : "First_steps.txt";
}

const char* sample_deck_text(void) {
    if(use_german) {
        return "#separator:tab\n"
               "#deck:Erste Schritte\n"
               "Was macht die OK-Taste?\t"
               "Sie zeigt die Antwort. Noch einmal OK heißt: Das wusste ich gut.\n"
               "Und wenn ich es nicht wusste?\t"
               "Mit Links und Rechts wählst du Falsch, Schwer, Gut oder Leicht. "
               "Daneben steht, wann die Karte wiederkommt.\n"
               "Vertippt?\t"
               "Drücke bei der nächsten Frage Links. Das nimmt die letzte Antwort zurück.\n"
               "Wie lese ich lange Karten?\t"
               "Mit Hoch und Runter blätterst du.\n"
               "Wie höre ich auf?\t"
               "Mit Zurück. Jede Antwort ist sofort gespeichert.\n"
               "Wie kommen meine Anki-Karten hierher?\t"
               "Wähle in der Liste „Stapel aus Anki holen“ und scanne den Code.\n";
    }
    return "#separator:tab\n"
           "#deck:First steps\n"
           "What does the OK button do?\t"
           "It shows the answer. Pressing OK again means: I knew that well.\n"
           "What if I did not know it?\t"
           "Left and Right choose Again, Hard, Good or Easy. "
           "Next to it you see when the card comes back.\n"
           "Pressed the wrong button?\t"
           "Press Left on the next question. That takes back your last answer.\n"
           "How do I read long cards?\t"
           "Up and Down scroll.\n"
           "How do I stop?\t"
           "Press Back. Every answer is saved right away.\n"
           "How do I get my Anki cards in here?\t"
           "Choose \"Get decks from Anki\" in the list and scan the code.\n";
}
